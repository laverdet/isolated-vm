export module util:utility.string.utility;
import :utility.string.fixed_string;
import :utility.string.transcode;
import std;

namespace util {

// Avoids `strlen` on embedded string content
export template <class Char, std::size_t Size>
// NOLINTNEXTLINE(modernize-avoid-c-arrays)
consteval auto string_view_from_linked_string_literal(const Char (&string)[ Size ]) -> std::basic_string_view<Char> {
	return std::basic_string_view{string, Size - 1};
}

// UTF-8 code points as `char`
export auto as_chars(const char8_t* utf8) -> const char* {
	return reinterpret_cast<const char*>(utf8);
}

export auto as_chars(std::u8string_view utf8) -> std::string_view {
	// NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
	return {as_chars(utf8.data()), utf8.size()};
}

// Invokes `function` with the UTF-8 encoding of `string` as a `std::string_view`
export template <class Char>
auto with_utf8(std::basic_string_view<Char> string, const auto& invoke) {
	return invoke(as_chars(transcode_string<char8_t>(string)));
}

export auto with_utf8(std::string_view latin1, const auto& invoke) {
	const auto is_ascii = [](char character) -> bool { return static_cast<unsigned>(character) < 0x80; };
	if (std::ranges::all_of(latin1, is_ascii)) {
		return invoke(latin1);
	} else {
		return invoke(as_chars(transcode_string<char8_t>(latin1)));
	}
}

export auto with_utf8(std::u8string_view utf8, const auto& invoke) {
	return invoke(as_chars(utf8));
}

} // namespace util
