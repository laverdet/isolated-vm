export module backend_napi_v8:script;
import :realm;
import auto_js;
import napi_js;
import std;
import util;

namespace backend_napi_v8 {

struct compile_script_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		std::optional<js::iv8::source_origin> origin;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"origin">, &compile_script_options::origin},
		};
};

struct run_script_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		std::optional<double> timeout;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"timeout">, &run_script_options::timeout},
		};
};

export class script_handle {
	public:
		using transfer_type = js::tagged_external<script_handle>;
		using script_type = js::iv8::shared_remote<js::iv8::script>;

		explicit script_handle(script_type script) :
				script_{std::move(script)} {}

		auto run(const environment::lock& lock, realm_handle* realm, run_script_options options) -> forward_promise_type;

		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<script_handle>>;
		static auto compile_script(const environment::lock& lock, agent_handle& agent, js::string_t code_string, compile_script_options options) -> forward_promise_type;

	private:
		script_type script_;
};

} // namespace backend_napi_v8
