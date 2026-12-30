module v8_js;
import :evaluation.code_cache;
import :evaluation.script;
import :unmaybe;
import auto_js;
import std;
import v8;

namespace js::iv8 {

auto script::compile(
	context_lock_witness lock,
	v8::Local<v8::String> code_string,
	source_origin source_origin,
	std::span<const std::byte> code_cache,
	std::optional<bool>& code_cache_rejected
) -> v8::MaybeLocal<script> {
	auto location = source_origin.location.value_or(source_location{});
	auto maybe_resource_name = js::transfer_in_strict<v8::MaybeLocal<v8::String>>(std::move(source_origin).name, lock);
	auto resource_name = v8::Local<v8::String>{};
	// nb: Empty handle is ok for `v8::ScriptOrigin`
	std::ignore = maybe_resource_name.ToLocal(&resource_name);
	auto origin = v8::ScriptOrigin{resource_name, location.line, location.column};
	// nb: `v8::ScriptCompiler::Source` takes ownership of the `CachedData`
	auto source = v8::ScriptCompiler::Source{code_string, origin, make_consumed_code_cache(code_cache).release()};
	auto unbound_script = v8::ScriptCompiler::CompileUnboundScript(lock.isolate(), &source, make_code_cache_compile_options(code_cache));
	code_cache_rejected = make_code_cache_rejected(code_cache, source);
	// nb: `As<script>()` doesn't work because `v8::UnboundScript` doesn't provide a `Cast` function
	return std::bit_cast<v8::MaybeLocal<script>>(unbound_script);
}

auto script::create_code_cache(isolate_lock_witness /*lock*/, v8::Local<script> script) -> js::array_buffer {
	return acquire_code_cache(script);
}

auto script::run(context_lock_witness lock) -> v8::Local<v8::Value> {
	auto allow_js = v8::Isolate::AllowJavascriptExecutionScope{lock.isolate()};
	return unmaybe(BindToCurrentContext()->Run(lock.context()));
}

} // namespace js::iv8
