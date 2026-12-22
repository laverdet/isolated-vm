export module backend_napi_v8:reference.agent;
import :lock;
import :reference;
import util;

namespace backend_napi_v8 {

// Agent [v8] `Reference` class
export class agent_reference_handle {
	public:
		using transfer_type = js::tagged_external<agent_reference_handle>;
		agent_reference_handle(js::iv8::isolate_lock_witness lock, reference_record::locals locals);
		// Accepts a record which belongs to this agent
		agent_reference_handle(const realm_scope& lock, const reference_record& record);

		// Dereferences the handle to transfer out of the agent
		[[nodiscard]] auto deref(js::iv8::isolate_lock_witness lock) const -> reference_record::locals;
		auto trace(cppgc::Visitor& visitor) const -> void;

		static auto construct(const realm_scope& lock, js::forward<v8::Local<v8::Value>> value) -> agent_reference_handle;
		static auto class_template(const agent_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_reference_handle>>;
		static auto class_template(const js::iv8::isolated::platform_isolate_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_reference_handle>>;
		static auto class_template(const realm_scope& lock) -> v8::Local<js::iv8::class_template_of<agent_reference_handle>>;

		consteval static auto class_definition() -> auto {
			return js::class_template{
				std::type_identity<agent_reference_handle>{},
				js::class_constructor{util::str<"Reference">, std::cw<&agent_reference_handle::construct>},
			};
		}

	private:
		v8::TracedReference<v8::Context> realm_;
		v8::TracedReference<v8::Value> value_;
};

} // namespace backend_napi_v8
