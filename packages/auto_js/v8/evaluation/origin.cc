module;
#include "auto_js/gcc_abi_tag.h"
export module v8_js:evaluation.origin;
import auto_js;
import std;
import util;

namespace js::iv8 {

export struct source_location {
		int line{};
		int column{};

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"line">, &source_location::line},
			js::struct_member{util::str<"column">, &source_location::column},
		};
};

export struct source_origin {
		std::optional<std::u16string> name;
		std::optional<source_location> location;

		GCC_ABI_TAG constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"name">, &source_origin::name},
			js::struct_member{util::str<"location">, &source_origin::location},
		};
};

} // namespace js::iv8
