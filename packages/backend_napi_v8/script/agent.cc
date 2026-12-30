module backend_napi_v8;
import :agent_handle;
import :script.agent;

namespace backend_napi_v8 {

agent_script_handle::agent_script_handle(js::iv8::isolate_lock_witness lock, v8::Local<js::iv8::script> script, std::optional<bool> cached_data_rejected) :
		script_{lock.isolate(), script},
		cached_data_rejected_{cached_data_rejected} {}

auto agent_script_handle::cached_data_rejected() const -> std::optional<bool> {
	return cached_data_rejected_;
}

auto agent_script_handle::create_cached_data(const realm_scope& lock) const -> js::forward<v8::Local<v8::Value>> {
	auto code_cache = js::iv8::script::create_code_cache(lock, deref_out(lock));
	auto size = code_cache.byte_length();
	auto buffer = js::transfer_in_strict<v8::Local<v8::ArrayBuffer>>(std::move(code_cache), lock);
	return js::forward{v8::Uint8Array::New(buffer, 0, size)};
}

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
	auto cached_data_rejected = std::optional<bool>{};
	auto script = js::iv8::unmaybe(js::iv8::script::compile(lock, *code_string, std::move(origin), consume_cached_data(options.cached_data), cached_data_rejected));
	return js::forward{class_template(lock)->construct(lock, lock, script, cached_data_rejected)};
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
