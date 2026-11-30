export module util:functional.elide;
import std;

namespace util {

// Lazy value creation. Enables construction of non-movable types via copy elision. Also, can be
// used for deferred construction for `try_emplace`.

// Adapted from discontinued proposal:
// https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p3288r0.html
export template <class Type, class Invocable, class... Args>
class elide {
	public:
		elide() = delete;
		elide(const elide&) = delete;
		elide(elide&&) = delete;
		~elide() = default;
		auto operator=(const elide&) -> elide& = delete;
		auto operator=(elide&&) -> elide& = delete;

		explicit constexpr elide(Invocable /*&&*/ invocable, Args /*&&*/... args) noexcept :
				invocable_{std::forward<Invocable>(invocable)},
				args_{std::forward<Args>(args)...} {
			static_assert(std::is_reference_v<Invocable>);
			static_assert((... && std::is_reference_v<Args>));
		}

		explicit constexpr elide(std::in_place_t /*in_place*/, Invocable invocable, Args... args) noexcept(
			std::is_nothrow_move_constructible_v<Invocable> && (... && std::is_nothrow_move_constructible_v<Args>)
		) :
				invocable_{std::move(invocable)},
				args_{std::move(args)...} {}

		// NOLINTNEXTLINE(google-explicit-constructor)
		constexpr operator Type() && noexcept(std::is_nothrow_invocable_v<Invocable, Args...>) {
			return std::apply(std::forward<Invocable>(invocable_), std::move(args_));
		}

	private:
		Invocable invocable_;
		std::tuple<Args...> args_;
};

template <class Invocable, class... Args>
elide(Invocable&&, Args&&...) -> elide<std::invoke_result_t<Invocable, Args...>, Invocable&&, Args&&...>;

template <class Invocable, class... Args>
elide(std::in_place_t, Invocable, Args...) -> elide<std::invoke_result_t<Invocable, Args...>, Invocable, Args...>;

// `util::constructor<T>` adapts a constructible type into a callable object. Great for use with
// `util::elide`.
template <class Type>
struct constructor_t {
		constexpr auto operator()(auto&&... args) const -> Type
			requires std::constructible_from<Type, decltype(args)...> {
			return Type(std::forward<decltype(args)>(args)...);
		}
};

export template <class Type>
constexpr inline auto constructor = constructor_t<Type>{};

} // namespace util
