export module backend_napi_v8:script;
import :code_cache;
import auto_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {

// `Script` constructor & `agent.compileScript` options
struct compile_script_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		cached_data_type cached_data;
		std::optional<js::iv8::source_origin> origin;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"cachedData">, &compile_script_options::cached_data},
			js::struct_member{util::str<"origin">, &compile_script_options::origin},
		};
};

// Host `script.run` options
struct run_script_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		std::optional<double> timeout;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"timeout">, &run_script_options::timeout},
		};
};

} // namespace backend_napi_v8
