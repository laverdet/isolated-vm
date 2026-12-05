export module util:utility.string.fixed_string;
import :utility.constant_wrapper;
import :utility.string.transcode;
import std;

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-array-to-pointer-decay, modernize-avoid-c-arrays)
namespace util {

// String holder compatible with non-type template parameters. Should be replaced with
// `define_static_string` in the future.
export template <class Type>
struct fixed_string;

template <class Char, std::size_t Extent>
struct fixed_string<Char[ Extent ]> {
		using type = Char[ Extent ];
		// NOLINTNEXTLINE(google-explicit-constructor)
		consteval fixed_string(const type& init) noexcept { std::copy_n(init, Extent, value); }

		constexpr friend auto operator==(std::basic_string_view<Char> left, const fixed_string& right) noexcept -> bool {
			return left == std::basic_string_view<Char>{right};
		}

		template <std::size_t Ex>
		consteval auto operator+(const fixed_string<Char[ Ex ]>& right) const noexcept
			-> fixed_string<Char[ Extent + Ex - 1 ]> {
			Char result[ Extent + Ex - 1 ];
			std::copy_n(value, Extent - 1, result);
			std::copy_n(right.value, Ex, result + Extent - 1);
			return util::fixed_string{result};
		}

		// NOLINTNEXTLINE(google-explicit-constructor)
		constexpr operator std::basic_string_view<Char>() const noexcept {
			return {value, Extent - 1};
		}

		type value;
};

template <class Char, std::size_t Extent>
fixed_string(const Char (&)[ Extent ]) -> fixed_string<Char[ Extent ]>;

// `util::str<"string">`
export template <fixed_string Value>
constexpr auto str = std::cw<Value>;

// Specialize `util::constant_wrapper_view` to convert to `std::basic_string_view`
template <class Char, std::size_t Extent, fixed_string<Char[ Extent ]> Value>
struct constant_wrapper_view<Value> : std::basic_string_view<Char> {
		constexpr constant_wrapper_view() noexcept : std::basic_string_view<Char>{Value.value, Extent - 1} {}
		explicit constexpr constant_wrapper_view(std::constant_wrapper<Value> /*cw*/) noexcept : constant_wrapper_view{} {}
		constexpr static auto& value = Value;
};

// Specialize `transcode_string` to return a `std::constant_wrapper`
export template <class To, class From, std::size_t Extent, fixed_string<From[ Extent ]> Value>
constexpr auto transcode_string(std::constant_wrapper<Value> /*cw*/) {
	constexpr auto chars = [] {
		constexpr auto make = [] { return transcode_string<To>(std::basic_string_view<From>{Value}); };
		std::array<To, make().size()> result{};
		std::ranges::copy(make(), result.data());
		return result;
	}();
	return [ & ]<std::size_t... Indices>(std::index_sequence<Indices...>) {
		// NOLINTNEXTLINE(modernize-avoid-c-arrays)
		constexpr To string[ chars.size() + 1 ] = {chars[ Indices ]..., 0};
		return util::str<string>;
	}(std::make_index_sequence<chars.size()>());
};

} // namespace util
// NOLINTEND(cppcoreguidelines-pro-bounds-array-to-pointer-decay, modernize-avoid-c-arrays)
