export module auto_js:intrinsics.primitive;
import std;

namespace js {

export struct undefined {
		[[nodiscard]] constexpr auto operator<=>(const undefined&) const = default;
};

export struct null {
		[[nodiscard]] constexpr auto operator<=>(const null&) const = default;
};

} // namespace js
