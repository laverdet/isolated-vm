export module backend_napi_v8:realm;
import :agent_handle;
import :environment;
import :module_;
import auto_js;
import napi_js;
import v8_js;

namespace backend_napi_v8 {

export class realm_handle {
	public:
		using transfer_type = js::tagged_external<realm_handle>;

		realm_handle(agent_handle agent, js::iv8::shared_remote<v8::Context> realm);

		auto agent() -> auto& { return agent_; }
		auto realm() -> auto& { return realm_; }

		auto acquire_global_object(const environment::lock& lock) -> forward_promise_type;
		auto instantiate_runtime(const environment::lock& lock) -> forward_promise_type;
		auto create_capability(const environment::lock& lock, capability_interface_type capability_interface, create_capability_options options) -> forward_promise_type;
		auto snapshot_modules(const environment::lock& lock) -> forward_promise_type;

		static auto create(const environment::lock& lock, agent_handle& agent) -> forward_promise_type;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<realm_handle>>;

	private:
		agent_handle agent_;
		js::iv8::shared_remote<v8::Context> realm_;
};

} // namespace backend_napi_v8
