export module backend_napi_v8:module_.agent;
import :lock;
import auto_js;
import util;
import v8_js;

namespace backend_napi_v8 {

// Agent [v8] `Module` class. It only arrives by transfer from the host, which compiles, links, and
// evaluates; the agent imports it through `rt.realm.dynamicImportHandler`.
export class agent_module_handle {
	public:
		using transfer_type = js::tagged_external<agent_module_handle>;
		agent_module_handle(js::iv8::isolate_lock_witness lock, v8::Local<js::iv8::module_record> module);

		// Dereferences the handle to transfer out of the agent
		[[nodiscard]] auto deref_out(js::iv8::isolate_lock_witness lock) const -> v8::Local<js::iv8::module_record>;
		auto trace(cppgc::Visitor& visitor) const -> void;

		static auto class_template(const agent_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_module_handle>>;
		static auto class_template(const js::iv8::isolated::platform_isolate_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_module_handle>>;
		static auto class_template(const realm_scope& lock) -> v8::Local<js::iv8::class_template_of<agent_module_handle>>;

		consteval static auto class_definition() -> auto {
			return js::class_template{
				std::type_identity<agent_module_handle>{},
				js::class_constructor{util::str<"Module">},
			};
		}

	private:
		v8::TracedReference<js::iv8::module_record> module_;
};

} // namespace backend_napi_v8
