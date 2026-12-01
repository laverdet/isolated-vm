export module auto_js:primitive.types;
import std;

namespace js {

export struct undefined {
		[[nodiscard]] constexpr auto operator<=>(const undefined&) const = default;
};

export struct null {
		[[nodiscard]] constexpr auto operator<=>(const null&) const = default;
};

// Any utf16 (canonical) or latin1 (optimized) string
export using string_t = std::variant<std::u16string, std::string>;

} // namespace js
