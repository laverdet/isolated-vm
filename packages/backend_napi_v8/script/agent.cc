module backend_napi_v8;
import :agent_handle;
import :script.agent;

namespace backend_napi_v8 {

agent_script_handle::agent_script_handle(js::iv8::isolate_lock_witness lock, v8::Local<js::iv8::script> script) :
		script_{lock.isolate(), script} {}

auto agent_script_handle::deref_out(js::iv8::isolate_lock_witness lock) const -> v8::Local<js::iv8::script> {
	return script_.Get(lock.isolate());
}

auto agent_script_handle::trace(cppgc::Visitor& visitor) const -> void {
	visitor.Trace(script_);
}

auto agent_script_handle::run(const realm_scope& lock) const -> js::forward<v8::Local<v8::Value>> {
	return js::forward{deref_out(lock)->run(lock)};
}

auto agent_script_handle::compile(const realm_scope& lock, js::forward<v8::Local<v8::String>> code_string, compile_script_options options) -> js::forward<v8::Local<v8::Object>> {
	auto origin = std::move(options).origin.value_or(js::iv8::source_origin{});
	auto script = js::iv8::unmaybe(js::iv8::script::compile(lock, *code_string, std::move(origin)));
	return js::forward{class_template(lock)->construct(lock, lock, script)};
}

auto agent_script_handle::class_template(const agent_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_script_handle>> {
	return lock->environment().class_template(lock, class_definition());
}

auto agent_script_handle::class_template(const js::iv8::isolated::platform_isolate_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_script_handle>> {
	return js::iv8::isolated::snapshot_agent::revive(lock).class_template(lock, class_definition());
}

auto agent_script_handle::class_template(const realm_scope& lock) -> v8::Local<js::iv8::class_template_of<agent_script_handle>> {
	return class_template(agent_lock{lock});
}

} // namespace backend_napi_v8
