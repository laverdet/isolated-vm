export module backend_napi_v8:realm;
import :agent_handle;
import :capability;
import :environment;
import :module_;
import auto_js;
import napi_js;
import std;
import v8_js;

namespace backend_napi_v8 {

// `Agent.createRealm()` options
export struct create_realm_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		using capabilities_type = js::dictionary<js::dictionary_tag, std::u16string, js::tagged_external<capability_handle>>;
		std::optional<capabilities_type> capabilities;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"capabilities">, &create_realm_options::capabilities},
		};
};

export class realm_handle {
	public:
		using transfer_type = js::tagged_external<realm_handle>;

		realm_handle(agent_handle agent, js::iv8::shared_remote<v8::Context> realm, std::vector<named_module_type> modules);

		auto agent() -> auto& { return agent_; }
		auto realm() -> auto& { return realm_; }

		[[nodiscard]] auto acquire_modules(const environment::lock& lock) const { return named_modules_result(lock, modules_); }
		auto acquire_global_object(const environment::lock& lock) -> forward_promise_type;
		auto release() -> void;

		static auto create(const environment::lock& lock, agent_handle& agent, create_realm_options options) -> forward_promise_type;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<realm_handle>>;

	private:
		agent_handle agent_;
		js::iv8::shared_remote<v8::Context> realm_;
		// Snapshot entrypoints and capabilities, by name
		std::vector<named_module_type> modules_;
};

} // namespace backend_napi_v8
