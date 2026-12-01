export module napi_js:api.uv_handle;
import nodejs;
import std;
import util;

namespace js::napi {

// Simple `uv_handle` wrapper which isolates all the pointer casting that needs to be done w/ the C
// API.
template <class Handle, class Type>
	requires std::is_trivial_v<Type> && (sizeof(Type) == sizeof(Handle::data))
class uv_typed_handle : util::non_moveable {
	public:
		// NOLINTNEXTLINE(google-explicit-constructor)
		operator Handle*() { return static_cast<Handle*>(&handle_); }
		// NOLINTNEXTLINE(google-explicit-constructor)
		operator uv_handle_t*() { return reinterpret_cast<uv_handle_t*>(&handle_); }
		// (non-const) returns data lvalue
		auto data() -> Type& {
			void* ptr = static_cast<void*>(&handle_.data);
			return *static_cast<Type*>(ptr);
		}
		// (const) returns data rvalue
		[[nodiscard]] auto data() const -> Type { return static_cast<Type>(handle_.data); }
		[[nodiscard]] auto loop() const -> uv_loop_t* { return handle_.loop; }
		[[nodiscard]] auto type() const -> uv_handle_type { return handle_.type; }

	private:
		Handle handle_;
};

// `uv_handle_t` subtype wrapper with uv-owned shared memory. An open handle must be closed before
// the handle is destroyed or it is UB.
template <class Handle, class Type>
class uv_handle_of
		: public util::pointer_facade,
			public std::enable_shared_from_this<uv_handle_of<Handle, Type>> {
	private:
		struct private_constructor {
				explicit private_constructor() = default;
		};
		using shared_ptr_type = std::shared_ptr<uv_handle_of>;
		using close_callback = util::function_ref<auto() noexcept -> void>;

	public:
		explicit uv_handle_of(const private_constructor& /*private*/, auto&&... args) :
				value_{std::forward<decltype(args)>(args)...} {}
		~uv_handle_of() = default;
		uv_handle_of() = delete;
		uv_handle_of(const uv_handle_of&) = delete;
		auto operator=(const uv_handle_of&) -> uv_handle_of& = delete;

		auto operator*() -> auto& { return value_; }
		auto close(close_callback close_hook) -> void;
		auto handle() -> auto& { return handle_; }
		auto open(const auto& init, uv_loop_t* loop, auto&&... args) -> void;

		static auto make(auto&&... args) -> shared_ptr_type;
		static auto unwrap(const Handle* handle) -> uv_handle_of&;

	private:
		uv_typed_handle<Handle, uv_handle_of*> handle_;
		close_callback close_hook_{[] noexcept -> void {}};
		void* self_ = nullptr;
		Type value_;
};

// ---

template <class Handle, class Type>
auto uv_handle_of<Handle, Type>::close(close_callback close_hook) -> void {
	close_hook_ = close_hook;
	uv_close(handle(), [](uv_handle_t* handle) -> void {
		auto& handle_of = *static_cast<uv_handle_of*>(std::exchange(handle->data, nullptr));
		auto* self = std::exchange(handle_of.self_, nullptr);
		handle_of.close_hook_();
		// nb: May destroy `handle_of`
		util::destroy_shared_ptr_control_block(self);
	});
}

template <class Handle, class Type>
auto uv_handle_of<Handle, Type>::open(const auto& init, uv_loop_t* loop, auto&&... args) -> void {
	if (init(loop, handle(), std::forward<decltype(args)>(args)...) != 0) {
		throw std::runtime_error{"Failed to open async handle"};
	}
	handle_.data() = this;
	self_ = util::release_shared_ptr_control_block(this->shared_from_this());
}

template <class Handle, class Type>
auto uv_handle_of<Handle, Type>::make(auto&&... args) -> shared_ptr_type {
	return std::make_shared<uv_handle_of>(private_constructor{}, std::forward<decltype(args)>(args)...);
}

template <class Handle, class Type>
auto uv_handle_of<Handle, Type>::unwrap(const Handle* handle) -> uv_handle_of& {
	return *static_cast<uv_handle_of*>(handle->data);
}

} // namespace js::napi
