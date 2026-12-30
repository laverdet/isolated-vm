export module backend_napi_v8:script.agent;
import :lock;
import :script;

namespace backend_napi_v8 {

// Agent [v8] `Script` class, from `rt.agent.compileScript`. `run` runs in the current realm.
export class agent_script_handle {
	public:
		using transfer_type = js::tagged_external<agent_script_handle>;
		agent_script_handle(js::iv8::isolate_lock_witness lock, v8::Local<js::iv8::script> script, std::optional<bool> cached_data_rejected = {});

		[[nodiscard]] auto cached_data_rejected() const -> std::optional<bool>;
		[[nodiscard]] auto create_cached_data(const realm_scope& lock) const -> js::forward<v8::Local<v8::Value>>;
		[[nodiscard]] auto deref_out(js::iv8::isolate_lock_witness lock) const -> v8::Local<js::iv8::script>;
		[[nodiscard]] auto run(const realm_scope& lock) const -> js::forward<v8::Local<v8::Value>>;
		auto trace(cppgc::Visitor& visitor) const -> void;

		static auto compile(const realm_scope& lock, js::forward<v8::Local<v8::String>> code_string, compile_script_options options) -> js::forward<v8::Local<v8::Object>>;
		static auto class_template(const agent_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_script_handle>>;
		static auto class_template(const js::iv8::isolated::platform_isolate_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_script_handle>>;
		static auto class_template(const realm_scope& lock) -> v8::Local<js::iv8::class_template_of<agent_script_handle>>;

		consteval static auto class_definition() -> auto {
			return js::class_template{
				std::type_identity<agent_script_handle>{},
				js::class_constructor{util::str<"Script">},
				js::class_getter{util::str<"cachedDataRejected">, std::cw<&agent_script_handle::cached_data_rejected>},
				js::class_method{util::str<"createCachedData">, std::cw<&agent_script_handle::create_cached_data>},
				js::class_method{util::str<"run">, std::cw<&agent_script_handle::run>},
			};
		}

	private:
		v8::TracedReference<js::iv8::script> script_;
		std::optional<bool> cached_data_rejected_;
};

} // namespace backend_napi_v8
