module backend_napi_v8;
import :agent_handle;
import :reference.agent;

namespace backend_napi_v8 {

agent_reference_handle::agent_reference_handle(js::iv8::isolate_lock_witness lock, reference_record::locals locals) :
		realm_{lock.isolate(), locals.realm},
		value_{lock.isolate(), locals.value} {}

agent_reference_handle::agent_reference_handle(const realm_scope& lock, const reference_record& record) :
		agent_reference_handle{lock, record.deref(lock)} {}

auto agent_reference_handle::deref(js::iv8::isolate_lock_witness lock) const -> reference_record::locals {
	auto* isolate = lock.isolate();
	return {realm_.Get(isolate), value_.Get(isolate)};
}

auto agent_reference_handle::trace(cppgc::Visitor& visitor) const -> void {
	visitor.Trace(realm_);
	visitor.Trace(value_);
}

auto agent_reference_handle::construct(const realm_scope& lock, js::forward<v8::Local<v8::Value>> value) -> agent_reference_handle {
	return agent_reference_handle{lock, {lock.context(), *value}};
}

auto agent_reference_handle::class_template(const agent_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_reference_handle>> {
	return lock->environment().class_template(lock, class_definition());
}

auto agent_reference_handle::class_template(const js::iv8::isolated::platform_isolate_lock& lock) -> v8::Local<js::iv8::class_template_of<agent_reference_handle>> {
	return js::iv8::isolated::snapshot_agent::revive(lock).class_template(lock, class_definition());
}

auto agent_reference_handle::class_template(const realm_scope& lock) -> v8::Local<js::iv8::class_template_of<agent_reference_handle>> {
	return class_template(agent_lock{lock});
}

} // namespace backend_napi_v8
