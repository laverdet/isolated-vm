export module util:functional.invoke_regular;
import :functional.elide;
import :utility;
import std;

namespace util {

// Value wrapper which can accept void values. `operator*` will return the underlying value.
template <class Type>
class regular_value : public std::type_identity<Type> {
	public:
		regular_value() = default;

		template <class... Args>
		constexpr explicit regular_value(std::in_place_t /*in_place*/, Args&&... args) :
				value_(std::forward<Args>(args)...) {}

		constexpr auto operator*() && -> Type&& { return std::move(value_); }
		constexpr auto value_or(const auto& /*nothing*/) && -> Type { return *std::move(*this); };

	private:
		Type value_;
};

template <>
class regular_value<void> {
	public:
		regular_value() = default;
		constexpr explicit regular_value(std::in_place_t /*in_place*/) {}

		constexpr auto operator*() && -> void {}

		template <class Type>
		constexpr auto value_or(Type value) && -> Type { return value; };
};

// Return a type pack containing the result of `invoke(args...)`. A `void` returns is an empty pack.
// nb: `void` invokes immediately, non-void returns a deferred `util::elide`.
export template <class Invoke, class... Args>
[[nodiscard]] constexpr auto invoke_elide_pack(Invoke&& invoke, Args&&... args) {
	using result_type = std::invoke_result_t<Invoke, Args...>;
	if constexpr (std::is_void_v<result_type>) {
		std::forward<Invoke>(invoke)(std::forward<Args>(args)...);
		return std::array<int, 0>{};
	} else {
		return std::array{util::elide{std::in_place, std::forward<Invoke>(invoke), std::forward<Args>(args)...}};
	}
}

// Invoke the function and return a `util::regular_value` wrapper
export template <class Invoke, class... Args>
constexpr auto invoke_regular(Invoke&& invoke, Args&&... args) {
	using result_type = std::invoke_result_t<Invoke, Args...>;
	auto [... value ] = invoke_elide_pack(std::forward<Invoke>(invoke), std::forward<Args>(args)...);
	return regular_value<result_type>{std::in_place, std::move(value)...};
}

} // namespace util
