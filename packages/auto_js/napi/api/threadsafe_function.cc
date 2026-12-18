export module napi_js:api.threadsafe_function;
import :api.invoke;
import nodejs;
import std;
import util;

namespace js::napi {

// View of a "threadsafe function" via napi. `Context` must be invocable with `(napi_env,
// napi_value, Message&)`. The function is owned by `storage`, which must outlive all views.
export template <class Context, class Message>
class threadsafe_function_of : util::non_copyable {
	public:
		class storage;
		using close_callback = std::function_ref<auto() noexcept -> void>;

		threadsafe_function_of() = default;
		threadsafe_function_of(const threadsafe_function_of&);
		threadsafe_function_of(threadsafe_function_of&&) noexcept;
		~threadsafe_function_of();
		auto operator=(const threadsafe_function_of&) -> threadsafe_function_of& = delete;
		auto operator=(threadsafe_function_of&&) -> threadsafe_function_of& = delete;

		auto ref(node_api_basic_env env) const noexcept -> void;
		auto unref(node_api_basic_env env) const noexcept -> void;
		auto operator()(Message message) const noexcept -> bool;
		auto operator*() const noexcept -> Context& { return get(); }
		explicit operator bool() const noexcept { return tsfn_ != nullptr; }

	private:
		explicit threadsafe_function_of(napi_threadsafe_function tsfn) noexcept : tsfn_{tsfn} {}
		auto get() const noexcept -> storage&;

		constexpr static auto trivial_message =
			std::is_trivially_destructible_v<Message> && sizeof(Message) <= sizeof(void*);
		mutable napi_threadsafe_function tsfn_{};
};

// Owns the function and its context. nodejs borrows the context until the finalizer runs, so
// `close()` must be invoked before destruction.
template <class Context, class Message>
class threadsafe_function_of<Context, Message>::storage : Context, util::non_moveable {
	public:
		explicit storage(auto& env, napi_value value, auto&&... args);
		~storage();

		auto close(close_callback callback) noexcept -> void;
		[[nodiscard]] auto function() const noexcept -> const threadsafe_function_of& { return function_; }

	private:
		friend threadsafe_function_of;
		close_callback close_hook_{[] noexcept -> void { std::terminate(); }};
		util::lockable<std::vector<std::unique_ptr<Message>>> orphans_;
		threadsafe_function_of function_;
};

// ---

// `threadsafe_function_of`
template <class Context, class Message>
threadsafe_function_of<Context, Message>::threadsafe_function_of(const threadsafe_function_of& that) :
		tsfn_{that.tsfn_} {
	if (that) {
		napi::invoke0_noexcept(napi_acquire_threadsafe_function, tsfn_);
	}
}

template <class Context, class Message>
threadsafe_function_of<Context, Message>::threadsafe_function_of(threadsafe_function_of&& that) noexcept :
		tsfn_{std::exchange(that.tsfn_, nullptr)} {}

template <class Context, class Message>
threadsafe_function_of<Context, Message>::~threadsafe_function_of() {
	if (*this) {
		napi::invoke0_noexcept(napi_release_threadsafe_function, tsfn_, napi_tsfn_release);
	}
}

template <class Context, class Message>
auto threadsafe_function_of<Context, Message>::ref(node_api_basic_env env) const noexcept -> void {
	napi::invoke0_noexcept(napi_ref_threadsafe_function, env, tsfn_);
}

template <class Context, class Message>
auto threadsafe_function_of<Context, Message>::unref(node_api_basic_env env) const noexcept -> void {
	napi::invoke0_noexcept(napi_unref_threadsafe_function, env, tsfn_);
}

template <class Context, class Message>
auto threadsafe_function_of<Context, Message>::operator()(Message message) const noexcept -> bool {
	auto check = [ & ](napi_status status) {
		switch (status) {
			case napi_ok:
				return true;
			case napi_queue_full:
				return false;
			case napi_closing:
				// nb: This is undocumented, but if you got this return it means the internal ref count was
				// decremented.
				this->tsfn_ = nullptr;
				return false;
			case napi_invalid_arg:
				std::terminate();
			default:
				std::unreachable();
		}
	};
	if constexpr (trivial_message) {
		auto* data = util::bit_padding_cast<void*>(message);
		return check(napi_call_threadsafe_function(tsfn_, data, napi_tsfn_nonblocking));
	} else {
		// nb: The context is read before the call. On `napi_closing` nodejs may have freed the function
		// object already, but the context belongs to `storage` which outlives every view.
		auto& context = get();
		auto message_ptr = std::make_unique<Message>(std::move(message));
		auto status = napi_call_threadsafe_function(tsfn_, message_ptr.get(), napi_tsfn_nonblocking);
		auto result = check(status);
		if (result) {
			message_ptr.release();
		} else if (status == napi_closing) {
			context.orphans_.write()->push_back(std::move(message_ptr));
		}
		return result;
	}
}

template <class Context, class Message>
auto threadsafe_function_of<Context, Message>::get() const noexcept -> storage& {
	auto* context = napi::invoke_noexcept(napi_get_threadsafe_function_context, tsfn_);
	return *static_cast<storage*>(context);
}

// `threadsafe_function_of::storage`
template <class Context, class Message>
threadsafe_function_of<Context, Message>::storage::storage(auto& env, napi_value value, auto&&... args) :
		Context{std::forward<decltype(args)>(args)...},
		function_{[ & ] -> threadsafe_function_of {
			constexpr auto name = std::string_view{"threadsafe_function_of"};
			auto resource_name = napi::invoke(napi_create_string_latin1, env, name.data(), name.size());
			// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
			auto callback = napi_threadsafe_function_call_js{[](napi_env env, napi_value value, void* context_ptr, void* data) -> void {
				auto& context = *static_cast<storage*>(context_ptr);
				if constexpr (trivial_message) {
					if (env != nullptr) {
						context(env, value, util::bit_truncation_cast<Message>(data));
					}
				} else {
					auto message = std::unique_ptr<Message>{static_cast<Message*>(data)};
					if (env != nullptr) {
						context(env, value, *message);
					}
				}
			}};
			auto finalize = napi_finalize{[](napi_env /*env*/, void* /*data*/, void* hint) -> void {
				static_cast<storage*>(hint)->close_hook_();
			}};
			auto* tsfn = napi::invoke(napi_create_threadsafe_function, env, value, nullptr, resource_name, 0, 1, nullptr, finalize, this, callback);
			return threadsafe_function_of{tsfn};
		}()} {}

template <class Context, class Message>
threadsafe_function_of<Context, Message>::storage::~storage() {
	if constexpr (!trivial_message) {
		// nb: Destroying a message may refuse further messages
		auto orphans = std::exchange(*orphans_.write(), {});
		while (!orphans.empty()) {
			orphans.clear();
			orphans = std::exchange(*orphans_.write(), {});
		}
	}
}

template <class Context, class Message>
auto threadsafe_function_of<Context, Message>::storage::close(close_callback callback) noexcept -> void {
	close_hook_ = callback;
	napi::invoke0_noexcept(napi_release_threadsafe_function, std::exchange(function_.tsfn_, nullptr), napi_tsfn_abort);
}

} // namespace js::napi
