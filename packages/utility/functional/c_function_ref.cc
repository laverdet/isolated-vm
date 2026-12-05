export module util:functional.c_function_ref;
import :utility;
import std;

namespace util {

// `void*` marker
export struct c_function_data;

template <class Type>
struct c_function_parameter : std::type_identity<Type> {};

template <>
struct c_function_parameter<c_function_data> : std::type_identity<void*> {};

template <class Type>
using c_function_parameter_t = c_function_parameter<Type>::type;

// Index of the data parameter: a single `c_function_data`, or otherwise a single `void*`
template <class... Args>
consteval auto c_function_data_index() -> std::size_t {
	constexpr auto index_of = []<class Type>(std::type_identity<Type> /*type*/) consteval -> std::size_t {
		constexpr auto [... ii ] = util::sequence<sizeof...(Args)>;
		static_assert((... + std::is_same_v<Args, Type>) == 1, "Signature needs a single data parameter");
		return (... + (std::is_same_v<Args, Type> ? ii : 0));
	};
	if constexpr ((... || std::is_same_v<Args, c_function_data>)) {
		return index_of(std::type_identity<c_function_data>{});
	} else {
		return index_of(std::type_identity<void*>{});
	}
}

// Casting thunk for functions accepting C-style callbacks with a data pointer. Same semantics as
// `std::function_ref`.
export template <class Signature>
class c_function_ref;

template <class Result, bool Nx, class... Args>
class c_function_ref<auto(Args...) noexcept(Nx)->Result> {
	private:
		constexpr static auto data_index = c_function_data_index<Args...>();

		// C callback which dispatches to `Invoke` with the data pointer, followed by the parameters
		// other than data
		template <auto Invoke>
		static auto thunk(c_function_parameter_t<Args>... args) noexcept(Nx) -> Result {
			constexpr auto [... ii ] = util::sequence<sizeof...(Args) - 1>;
			return Invoke(args...[ data_index ], std::move(args...[ ii < data_index ? ii : ii + 1 ])...);
		}

	public:
		using function_type = auto(c_function_parameter_t<Args>...) noexcept(Nx) -> Result;

		// Reference to an invocable object
		template <class Object>
			requires(!std::is_base_of_v<c_function_ref, Object>)
		// NOLINTNEXTLINE(google-explicit-constructor)
		constexpr c_function_ref(Object& object) noexcept :
				function_{&thunk<[](void* data, auto&&... args) noexcept(Nx) -> Result {
					return std::invoke_r<Result>(*static_cast<Object*>(data), std::forward<decltype(args)>(args)...);
				}>},
				// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
				data_{const_cast<void*>(static_cast<const void*>(std::addressof(object)))} {}

		// Bound function constant
		template <auto Function, class Object>
		constexpr c_function_ref(std::constant_wrapper<Function> /*function*/, Object& bound) noexcept :
				function_{&thunk<[](void* data, auto&&... args) noexcept(Nx) -> Result {
					return std::invoke_r<Result>(Function, *static_cast<Object*>(data), std::forward<decltype(args)>(args)...);
				}>},
				// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
				data_{const_cast<void*>(static_cast<const void*>(std::addressof(bound)))} {}

		template <auto Function, class Object>
		constexpr c_function_ref(std::constant_wrapper<Function> /*function*/, Object* bound) noexcept :
				function_{&thunk<[](void* data, auto&&... args) noexcept(Nx) -> Result {
					return std::invoke_r<Result>(Function, static_cast<Object*>(data), std::forward<decltype(args)>(args)...);
				}>},
				// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
				data_{const_cast<void*>(static_cast<const void*>(bound))} {}

		[[nodiscard]] constexpr auto function() const noexcept -> function_type* { return function_; }
		[[nodiscard]] constexpr auto data() const noexcept -> void* { return data_; }

	private:
		function_type* function_;
		void* data_;
};

// Function pointer signature, as in C API callback typedefs
template <class Signature>
class c_function_ref<Signature*> : public c_function_ref<Signature> {
	public:
		using c_function_ref<Signature>::c_function_ref;
};

// A single `void*` is the data parameter, otherwise `c_function_data` marks it
static_assert(std::is_same_v<c_function_ref<auto(int, void*)->double>::function_type, auto(int, void*)->double>);
static_assert(std::is_same_v<c_function_ref<auto (*)(void*, int) noexcept -> void>::function_type, auto(void*, int) noexcept -> void>);
static_assert(std::is_same_v<c_function_ref<auto(void*, c_function_data, int)->void>::function_type, auto(void*, void*, int)->void>);

} // namespace util
