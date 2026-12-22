export module backend_napi_v8:script.host;
import :realm;
import :script;

namespace backend_napi_v8 {

// Host [nodejs] `Script` class
export class host_script_handle {
	public:
		using transfer_type = js::tagged_external<host_script_handle>;
		using script_type = js::iv8::shared_remote<js::iv8::script>;

		explicit host_script_handle(script_type script) :
				script_{std::move(script)} {}

		auto run(const environment::lock& lock, realm_handle* realm, run_script_options options) -> forward_promise_type;

		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<host_script_handle>>;
		static auto compile_script(const environment::lock& lock, agent_handle& agent, js::string_t code_string, compile_script_options options) -> forward_promise_type;

	private:
		script_type script_;
};

} // namespace backend_napi_v8
