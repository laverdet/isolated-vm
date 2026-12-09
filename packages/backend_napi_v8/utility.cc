module backend_napi_v8;
import :utility;
import auto_js;
import std;

namespace backend_napi_v8 {

auto compare_strings(const js::string_t& left, const js::string_t& right) -> std::strong_ordering {
	constexpr auto compare_codepoint = [](const auto& left, const auto& right) -> std::strong_ordering {
		constexpr auto compare_char = [](auto left, auto right) -> std::strong_ordering {
			auto codepoint_of = [](auto code) -> char16_t {
				return static_cast<char16_t>(static_cast<std::make_unsigned_t<decltype(code)>>(code));
			};
			return codepoint_of(left) <=> codepoint_of(right);
		};
		return std::lexicographical_compare_three_way(left.begin(), left.end(), right.begin(), right.end(), compare_char);
	};
	return std::visit(compare_codepoint, left, right);
}

auto string_equal(const js::string_t& left, const js::string_t& right) -> bool {
	return std::is_eq(compare_strings(left, right));
}

auto string_less(const js::string_t& left, const js::string_t& right) -> bool {
	return std::is_lt(compare_strings(left, right));
}

} // namespace backend_napi_v8
