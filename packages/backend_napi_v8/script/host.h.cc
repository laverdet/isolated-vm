export module backend_napi_v8:script.host;
import :realm;
import :script;

namespace backend_napi_v8 {

// Host [nodejs] `Script` class
export class host_script_handle {
	public:
		using transfer_type = js::tagged_external<host_script_handle>;
		host_script_handle(agent_handle agent, const js::iv8::remote_handle_lock& lock, v8::Local<js::iv8::script> script, std::optional<bool> cached_data_rejected = {});

		[[nodiscard]] auto cached_data_rejected() const -> std::optional<bool>;
		auto create_cached_data(const environment::lock& lock) -> forward_promise_type;
		[[nodiscard]] auto deref_in(const realm_scope& lock) const -> v8::Local<js::iv8::script>;
		auto run(const environment::lock& lock, realm_handle* realm, run_script_options options) -> forward_promise_type;

		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<host_script_handle>>;
		static auto compile_script(const environment::lock& lock, agent_handle& agent, js::string_t code_string, compile_script_options options) -> forward_promise_type;

	private:
		agent_handle agent_;
		js::iv8::shared_remote<js::iv8::script> script_;
		std::optional<bool> cached_data_rejected_;
};

} // namespace backend_napi_v8
