module;
#include <version>
export module util:functional.function_ref;
import :type_traits;
import std;

// Minimal polyfill for `std::function_ref`
#if __cpp_lib_function_ref < 202603L
namespace std {

export template <class Signature>
class function_ref;

template <class Result, bool Nx, class... Args>
class function_ref<auto(Args...) noexcept(Nx)->Result> {
	public:
		template <class Function>
		// NOLINTNEXTLINE(google-explicit-constructor)
		function_ref(Function* function) noexcept :
				invoke_{[](void* ptr, Args... args) noexcept(Nx) -> Result {
					return std::invoke_r<Result>(reinterpret_cast<Function*>(ptr), std::forward<Args>(args)...);
				}},
				ptr_{reinterpret_cast<void*>(function)} {}

		template <class Object, class Value = std::remove_reference_t<Object>>
			requires(!std::is_same_v<std::remove_cv_t<Value>, function_ref>)
		// NOLINTNEXTLINE(google-explicit-constructor)
		constexpr function_ref(Object&& object) noexcept :
				invoke_{[](void* ptr, Args... args) noexcept(Nx) -> Result {
					return std::invoke_r<Result>(*static_cast<Value*>(ptr), std::forward<Args>(args)...);
				}},
				// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
				ptr_{const_cast<void*>(static_cast<const void*>(std::addressof(object)))} {}

		// Function constant
		template <auto Function>
		// NOLINTNEXTLINE(google-explicit-constructor)
		constexpr function_ref(constant_wrapper<Function> /*function*/) noexcept :
				invoke_{[](void* /*ptr*/, Args... args) noexcept(Nx) -> Result {
					return std::invoke_r<Result>(Function, std::forward<Args>(args)...);
				}},
				ptr_{} {}

		// Bound function constant
		template <auto Function, class Object, class Value = std::remove_reference_t<Object>>
		constexpr function_ref(constant_wrapper<Function> /*function*/, Object&& bound) noexcept :
				invoke_{[](void* ptr, Args... args) noexcept(Nx) -> Result {
					return std::invoke_r<Result>(Function, *static_cast<Value*>(ptr), std::forward<Args>(args)...);
				}},
				// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
				ptr_{const_cast<void*>(static_cast<const void*>(std::addressof(bound)))} {}

		template <auto Function, class Object>
		constexpr function_ref(constant_wrapper<Function> /*function*/, Object* bound) noexcept :
				invoke_{[](void* ptr, Args... args) noexcept(Nx) -> Result {
					return std::invoke_r<Result>(Function, static_cast<Object*>(ptr), std::forward<Args>(args)...);
				}},
				// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
				ptr_{const_cast<void*>(static_cast<const void*>(bound))} {}

		constexpr auto operator()(Args... args) const noexcept(Nx) -> Result {
			return invoke_(ptr_, std::forward<Args>(args)...);
		}

	private:
		using invoke_type = auto(void*, Args...) noexcept(Nx) -> Result;

		invoke_type* invoke_;
		void* ptr_;
};

// Deduction guide helper for bound object ref
template <class Signature>
struct function_ref_deduction_guide;

template <class Result, bool Nx, class Object, class... Args>
struct function_ref_deduction_guide<auto(Object, Args...) noexcept(Nx)->Result>
		: std::type_identity<auto(Args...) noexcept(Nx)->Result> {};

export template <class Function>
function_ref(Function*) -> function_ref<Function>;

export template <auto Function>
function_ref(constant_wrapper<Function>) -> function_ref<std::remove_pointer_t<decltype(Function)>>;

export template <auto Function>
function_ref(constant_wrapper<Function>, auto&&)
	-> function_ref<typename function_ref_deduction_guide<util::function_signature_t<decltype(Function)>>::type>;

} // namespace std
#endif
