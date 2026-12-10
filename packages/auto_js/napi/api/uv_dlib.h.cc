export module napi_js:api.uv_dlib;
import nodejs;
import std;

namespace js::napi {

export class uv_dlib {
	public:
		// Constructor must take `std::string` because it needs to be null-terminated.
		explicit uv_dlib(const std::string& filename);
		uv_dlib(const uv_dlib&) = delete;
		uv_dlib(uv_dlib&&) noexcept;
		auto operator=(const uv_dlib&) -> uv_dlib& = delete;
		auto operator=(uv_dlib&&) noexcept -> uv_dlib&;
		~uv_dlib();

		template <class Type>
		[[nodiscard]] auto symbol(const std::string& name) -> Type* {
			return static_cast<Type*>(symbol_address(name));
		}

	private:
		[[nodiscard]] auto symbol_address(const std::string& name) -> void*;

		uv_lib_t lib_;
};

} // namespace js::napi
