module;
#include <version>
export module util:functional.move_only_function;
import :type_traits;
import std;

#ifndef __cpp_lib_move_only_function
namespace std {
namespace detail {
// Pretend to be copyable, for `std::any`, but terminate if someone tries it.
template <class Type>
struct fake_copyable : Type {
		fake_copyable(const fake_copyable&) noexcept : Type{[] -> Type&& { std::terminate(); }()} {}
		fake_copyable(fake_copyable&& right) noexcept(std::is_nothrow_move_constructible_v<Type>) : Type{std::move(right)} {}
		explicit fake_copyable(Type&& right) noexcept(std::is_nothrow_move_constructible_v<Type>) : Type{std::move(right)} {}
		~fake_copyable() = default;
		auto operator=(const fake_copyable&) -> fake_copyable& = delete;
		auto operator=(fake_copyable&&) -> fake_copyable& = delete;
};
} // namespace detail

// Minimal polyfill for `std::move_only_function`. `std::any` has more-or-less the same small object
// semantics that we need.
export template <class Signature>
class move_only_function;

template <class... Args, bool Nx, class Result>
class move_only_function<auto(Args...) noexcept(Nx)->Result> {
	public:
		move_only_function() = default;

		template <class Function>
		// NOLINTNEXTLINE(google-explicit-constructor)
		move_only_function(Function function) :
				instance_{detail::fake_copyable<Function>{std::move(function)}},
				invoke_{[](std::any& instance, Args... args) noexcept(Nx) -> Result {
					return std::any_cast<detail::fake_copyable<Function>&>(instance)(std::forward<Args>(args)...);
				}} {}

		constexpr explicit operator bool() const { return instance_.has_value(); }

		constexpr auto operator()(Args... args) noexcept(Nx) -> Result {
			return invoke_(instance_, std::forward<Args>(args)...);
		}

	private:
		using invoke_type = auto(std::any&, Args...) noexcept(Nx) -> Result;
		std::any instance_;
		invoke_type* invoke_;
};

template <class... Args, bool Nx, class Result>
class move_only_function<auto(Args...) const noexcept(Nx)->Result> {
	private:
		using invoke_type = auto(const std::any&, Args...) noexcept(Nx) -> Result;
		constexpr move_only_function(std::any instance, invoke_type* invoke) noexcept :
				instance_{std::move(instance)},
				invoke_{invoke} {}

	public:
		move_only_function() = default;

		template <class Function>
		// NOLINTNEXTLINE(google-explicit-constructor)
		move_only_function(Function function) :
				instance_{detail::fake_copyable<Function>{std::move(function)}},
				invoke_{[](const std::any& instance, Args... args) noexcept(Nx) -> Result {
					return std::any_cast<const detail::fake_copyable<Function>&>(instance)(std::forward<Args>(args)...);
				}} {}

		constexpr explicit operator bool() const { return instance_.has_value(); }

		constexpr auto operator()(Args... args) const noexcept(Nx) -> Result {
			return invoke_(instance_, std::forward<Args>(args)...);
		}

	private:
		std::any instance_;
		invoke_type* invoke_;
};

template <class Function>
move_only_function(Function) -> move_only_function<util::function_signature_t<Function>>;

} // namespace std
#endif
