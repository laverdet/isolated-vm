module;
#include <version>
export module util:utility.constant_wrapper;
import std;

// Minimal polyfill for `std::cw`
#if __cpp_lib_constant_wrapper < 202606L
namespace std {
export template <auto Value>
struct constant_wrapper;

template <class Value>
concept constexpr_param = requires { typename constant_wrapper<Value::value>; };

struct cw_operators {
		template <constexpr_param Left, constexpr_param Right>
		constexpr friend auto operator==(Left, Right) noexcept -> constant_wrapper<(Left::value == Right::value)> { return {}; }
		template <constexpr_param Left, constexpr_param Right>
		constexpr friend auto operator+(Left, Right) noexcept -> constant_wrapper<(Left::value + Right::value)> { return {}; }
		template <constexpr_param Left, constexpr_param Right>
		constexpr friend auto operator<(Left, Right) noexcept -> constant_wrapper<(Left::value < Right::value)> { return {}; }
		template <constexpr_param Left, constexpr_param Right>
		constexpr friend auto operator>(Left, Right) noexcept -> constant_wrapper<(Left::value > Right::value)> { return {}; }
		template <constexpr_param Left, constexpr_param Right>
		constexpr friend auto operator<=(Left, Right) noexcept -> constant_wrapper<(Left::value <= Right::value)> { return {}; }
		template <constexpr_param Left, constexpr_param Right>
		constexpr friend auto operator>=(Left, Right) noexcept -> constant_wrapper<(Left::value >= Right::value)> { return {}; }

		template <constexpr_param Operand>
		constexpr friend auto operator-(Operand) noexcept -> constant_wrapper<(-Operand::value)> { return {}; }
};

template <auto Value>
struct constant_wrapper : cw_operators {
		using value_type = decltype(Value);
		using type = constant_wrapper;
		const constexpr static auto& value = Value;
		// NOLINTNEXTLINE(google-explicit-constructor)
		constexpr operator decltype(value)() const noexcept { return value; }

		template <class... Args>
			requires std::invocable<const value_type&, Args...>
		constexpr static auto operator()(Args&&... args) noexcept(std::is_nothrow_invocable_v<const value_type&, Args...>) -> decltype(auto) {
			return std::invoke(value, std::forward<Args>(args)...);
		}
};

export template <auto Value>
constexpr auto cw = constant_wrapper<Value>{};
} // namespace std
#endif

namespace util {

// `std::constant_wrapper` meta-wrapper
export template <auto Value>
struct constant_wrapper_view : std::constant_wrapper<Value> {
		constant_wrapper_view() = default;
		explicit constexpr constant_wrapper_view(std::constant_wrapper<Value> /*cw*/) noexcept {}
};

} // namespace util
