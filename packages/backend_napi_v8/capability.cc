module backend_napi_v8;
import :capability;
import :environment;
import :lock;
import :reference;
import :utility;
import auto_js;
import napi_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {

// Similar to `std::promise` / `std::future` except an abandoned promise resolves `std::nullopt`.
class capability_function_handle::sync_binding::result {
	public:
		using value_type = std::expected<js::value_t, js::error_value>;
		class future;
		class promise;

		static auto make() -> std::tuple<promise, future>;

	private:
		util::lockable_with<std::optional<value_type>, {.interuptable = true, .notifiable = true}> state_;
};

// Host side
class capability_function_handle::sync_binding::result::promise : util::non_copyable {
	public:
		promise(const promise&) = delete;
		promise(promise&&) = default;
		~promise() {
			if (state_) {
				set_value(value_type{std::in_place, js::null{}});
			}
		}
		auto operator=(const promise&) -> promise& = delete;
		auto operator=(promise&&) noexcept -> promise& = default;

		// Settling more than once is UB
		auto set_value(value_type value) -> void {
			std::exchange(state_, nullptr)->state_.write_notify()->emplace(std::move(value));
		}

	private:
		friend class result;
		explicit promise(std::shared_ptr<result> state) : state_{std::move(state)} {}

		std::shared_ptr<result> state_;
};

// Isolate side
class capability_function_handle::sync_binding::result::future : util::non_copyable {
	public:
		// Blocks until the value is settled. The result is empty if `stop_token` is stopped first.
		auto get(util::inplace_stop_token stop_token) -> std::optional<value_type> {
			auto lock = state_->state_.write_waitable(&std::optional<value_type>::has_value);
			lock.wait(stop_token);
			return std::move(*lock);
		}

	private:
		friend class result;
		explicit future(std::shared_ptr<result> state) : state_{std::move(state)} {}

		std::shared_ptr<result> state_;
};

auto capability_function_handle::sync_binding::result::make() -> std::tuple<promise, future> {
	auto state = std::make_shared<result>();
	return {promise{state}, future{std::move(state)}};
}

// `capability_function_handle::sync_binding`
capability_function_handle::sync_binding::sync_binding(const environment::lock& lock, js::napi::local_of<js::function_tag> callback) :
		scheduler_{lock->scheduler().make_ref(lock)},
		callback_{js::napi::make_unique_remote(lock, callback)} {}

auto capability_function_handle::sync_binding::invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> js::forward<v8::Local<v8::Value>> {
	auto [ promise, future ] = sync_binding::result::make();
	(*scheduler_)(
		// Invoked in the node thread. Invokes `callback(...params)` and settles `promise` through one
		// of the two functions.
		[](
			napi_env nenv,
			napi_value /*nothing*/,
			sync_binding::result::promise promise,
			const js::napi::remote<js::function_tag>& callback,
			js::values_vector_t params
		) -> void {
			auto& host_environment = napi::environment::unsafe_get_environment_as<environment>(nenv);
			auto lock = environment::lock{napi::environment_lock_witness::make_witness(host_environment), host_environment};
			// `resolve` & `reject` share ownership of the promise
			const auto shared = std::make_shared<sync_binding::result::promise>(std::move(promise));
			auto dispatched = napi::invoke_externalized_error_scope(lock, [ & ] -> void {
				auto resolve = js::free_function{
					[ shared ](const environment::lock& lock, js::forward<js::napi::local_of<>> value) -> void {
						shared->set_value(napi::invoke_externalized_error_scope(lock, [ & ] -> js::value_t {
							return transfer_from_host<js::value_t>(lock, *value);
						}));
					},
				};
				auto reject = js::free_function{
					[ shared ](const environment::lock& lock, js::forward<js::napi::local_of<>> reason) -> void {
						shared->set_value(std::unexpected{napi::externalize_caught_error(lock, *reason)});
					},
				};
				auto params_value = js::napi::local_of<js::list_tag>::from(js::transfer_in_strict<napi_value>(std::move(params), lock, accept_references));
				auto [ resolve_value, reject_value ] = [ & ] -> auto {
					using transfer_type = std::array<js::napi::local_of<js::function_tag>, 2>;
					auto subject = [ & ] -> auto { return std::forward_as_tuple(std::move(resolve), std::move(reject)); };
					return js::transfer_in_strict<transfer_type>(subject(), lock);
				}();
				callback.deref(lock)->invoke_async(lock, params_value, resolve_value, reject_value);
			});
			if (!dispatched) {
				shared->set_value(std::unexpected{std::move(dispatched).error()});
			}
		},
		std::move(promise),
		std::cref(*callback_),
		transfer_from_runtime<js::values_vector_t>(lock, arguments)
	);
	// Block until the host settles, or the agent is terminated.
	auto& scheduler = lock->storage()->foreground_runner().scheduler();
	auto value = scheduler.suspend([ & ] -> auto {
		auto suspension = js::iv8::isolated::executor::timeout::suspension{lock->executor()};
		auto unlock = js::iv8::isolated::executor::unlock{util::slice(lock), lock->executor()};
		return future.get(lock->executor().stop_token());
	});
	if (value) {
		if (*value) {
			// Resolved
			return js::forward{js::transfer_in_strict<v8::Local<v8::Value>>(**std::move(value), lock, accept_references)};
		} else {
			// Rejected
			lock.isolate()->ThrowException(js::transfer_in_strict<v8::Local<v8::Value>>(std::move(value)->error(), lock));
			throw js::iv8::pending_error{};
		}
	} else {
		// Abandoned
		return js::forward{js::transfer_in_strict<v8::Local<v8::Value>>(js::null{}, lock)};
	}
}

// `capability_function_handle::void_binding`
capability_function_handle::void_binding::void_binding(const environment::lock& lock, js::napi::local_of<js::function_tag> callback) :
		scheduler_{lock->scheduler().make_ref(lock)},
		callback_{js::napi::make_shared_remote(lock, callback)} {}

auto capability_function_handle::void_binding::invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> void {
	(*scheduler_)(
		[](
			napi_env nenv,
			napi_value /*nothing*/,
			js::napi::shared_remote<js::function_tag> callback,
			js::values_vector_t params
		) -> void {
			auto& host_environment = napi::environment::unsafe_get_environment_as<environment>(nenv);
			auto lock = environment::lock{napi::environment_lock_witness::make_witness(host_environment), host_environment};
			napi::invoke_uncaught_error_scope(lock, [ & ] -> void {
				auto argv = js::transfer_in_strict<std::vector<napi_value>>(std::move(params), lock, accept_references);
				callback->deref(lock)->invoke(lock, argv);
			});
		},
		callback_,
		transfer_from_runtime<js::values_vector_t>(lock, arguments)
	);
}

// `capability_function_handle`
auto capability_function_handle::acquire() && -> binding_type {
	if (!binding_) {
		throw js::runtime_error{u"Capability function was already used"};
	}
	return *std::exchange(binding_, std::nullopt);
}

auto capability_function_handle::sync(const environment::lock& lock, forward_callback_type callback) -> forward_function_type {
	auto binding = binding_type{std::in_place_type<sync_binding>, lock, *callback};
	return js::forward{class_template(lock)->construct(lock, std::move(binding))};
}

auto capability_function_handle::void_(const environment::lock& lock, forward_callback_type callback) -> forward_function_type {
	auto binding = binding_type{std::in_place_type<void_binding>, lock, *callback};
	return js::forward{class_template(lock)->construct(lock, std::move(binding))};
}

auto capability_function_handle::class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<capability_function_handle>> {
	return lock->class_template(
		std::type_identity<capability_function_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"CapabilityFunction">},
		}
	);
}

// `capability_handle`
capability_handle::capability_handle(capability_interface_type capability_interface) {
	// Host functions are taken from `CapabilityFunction` handles, plain values are kept as-is
	constexpr auto unwrap = util::overloaded{
		[](js::tagged_external<capability_function_handle> handle) -> export_type {
			return std::move(*handle).acquire();
		},
		[](auto value) -> export_type { return value; },
	};
	exports_.emplace(
		std::from_range,
		std::move(capability_interface) |
			std::views::transform([ & ](auto pair) -> std::pair<js::string_t, export_type> {
				auto [ key, value ] = std::move(pair);
				return {std::move(key), std::visit(unwrap, std::move(value))};
			})
	);
}

auto capability_handle::acquire() && -> exports_type {
	if (!exports_) {
		throw js::runtime_error{u"Capability was already used"};
	}
	return *std::exchange(exports_, std::nullopt);
}

auto capability_handle::class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<capability_handle>> {
	return lock->class_template(
		std::type_identity<capability_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"Capability">, &construct},
			js::class_static{util::str<"sync">, &capability_function_handle::sync},
			js::class_static{util::str<"void">, &capability_function_handle::void_},
		}
	);
}

// `capability_bindings`
using capability_bindings_external = js::iv8::untagged_external<capability_bindings>;

auto capability_bindings::bind(
	const js::iv8::isolated::platform_isolate_lock& lock,
	capability_function_handle::binding_type binding
) -> v8::Local<v8::FunctionTemplate> {
	auto make_template = [ & ](auto trampoline, std::size_t index) -> v8::Local<v8::FunctionTemplate> {
		auto data = js::transfer_in_strict<v8::Local<v8::Primitive>>(static_cast<std::uint32_t>(index), lock);
		return js::iv8::isolated::make_stateless_function_template(lock, js::free_function{trampoline}, data);
	};
	return std::visit(
		util::overloaded{
			[ & ](capability_function_handle::sync_binding binding) -> v8::Local<v8::FunctionTemplate> {
				sync_.push_back(std::move(binding));
				return make_template(std::cw<&sync_trampoline>, sync_.size() - 1);
			},
			[ & ](capability_function_handle::void_binding binding) -> v8::Local<v8::FunctionTemplate> {
				void_.push_back(std::move(binding));
				return make_template(std::cw<&void_trampoline>, void_.size() - 1);
			},
		},
		std::move(binding)
	);
}

auto capability_bindings::install(const agent_lock& lock, v8::Local<v8::Context> context, capability_bindings bindings) -> void {
	context->SetEmbedderDataV2(embedder_data_index, capability_bindings_external::make_collected(lock, std::move(bindings)));
}

auto capability_bindings::get(const realm_scope& lock) -> const capability_bindings& {
	auto data = lock.context()->GetEmbedderDataV2(embedder_data_index);
	return *data.As<v8::Value>().As<capability_bindings_external>()->value();
}

// Trampolines
auto binding_index(const realm_scope& lock, const js::iv8::callback_info& arguments) -> std::size_t {
	return js::transfer_out<std::uint32_t>(arguments.data().As<v8::Value>(), lock);
}

auto sync_trampoline(const realm_scope& lock, js::rest /*rest*/, js::forward<js::iv8::callback_info, js::vector_tag> arguments) -> js::forward<v8::Local<v8::Value>> {
	return capability_bindings::get(lock).sync_binding(binding_index(lock, *arguments)).invoke(lock, *arguments);
}

auto void_trampoline(const realm_scope& lock, js::rest /*rest*/, js::forward<js::iv8::callback_info, js::vector_tag> arguments) -> void {
	capability_bindings::get(lock).void_binding(binding_index(lock, *arguments)).invoke(lock, *arguments);
}

} // namespace backend_napi_v8
