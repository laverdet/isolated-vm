export module v8_js:evaluation.code_cache;
import auto_js;
import std;
import v8;

namespace js::iv8 {

auto make_consumed_code_cache(std::span<const std::byte> code_cache) -> std::unique_ptr<v8::ScriptCompiler::CachedData>;
auto make_code_cache_compile_options(std::span<const std::byte> code_cache) -> v8::ScriptCompiler::CompileOptions;
auto make_code_cache_rejected(std::span<const std::byte> code_cache, const v8::ScriptCompiler::Source& source) -> std::optional<bool>;
auto acquire_code_cache(std::unique_ptr<v8::ScriptCompiler::CachedData> cached_data) -> js::array_buffer;

// ---

template <class Type>
auto acquire_code_cache(v8::Local<Type> evaluator) {
	return acquire_code_cache(std::unique_ptr<v8::ScriptCompiler::CachedData>{v8::ScriptCompiler::CreateCodeCache(evaluator)});
}

} // namespace js::iv8
