module backend_napi_v8;
import :agent_handle;
import :module_.agent;

namespace backend_napi_v8 {

agent_module_handle::agent_module_handle(js::iv8::isolate_lock_witness lock, v8::Local<js::iv8::module_record> module) :
		module_{lock.isolate(), module} {}

auto agent_module_handle::deref_out(js::iv8::isolate_lock_witness lock) const -> v8::Local<js::iv8::module_record> {
	return module_.Get(lock.isolate());
}

auto agent_module_handle::trace(cppgc::Visitor& visitor) const -> void {
	visitor.Trace(module_);
}

auto agent_module_handle::class_template(const agent_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_module_handle>> {
	return lock->environment().class_template(lock, class_definition());
}

auto agent_module_handle::class_template(const js::iv8::isolated::platform_isolate_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_module_handle>> {
	return js::iv8::isolated::snapshot_agent::revive(lock).class_template(lock, class_definition());
}

auto agent_module_handle::class_template(const realm_scope& lock) -> v8::Local<js::iv8::class_template_of<agent_module_handle>> {
	return class_template(agent_lock{lock});
}

} // namespace backend_napi_v8
