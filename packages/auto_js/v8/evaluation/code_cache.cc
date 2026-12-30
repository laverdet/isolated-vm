module;
#include <cassert>
module v8_js;
import :evaluation.code_cache;
import auto_js;
import std;
import v8;

namespace js::iv8 {

auto make_consumed_code_cache(std::span<const std::byte> code_cache) -> std::unique_ptr<v8::ScriptCompiler::CachedData> {
	if (code_cache.empty()) {
		return nullptr;
	}
	if (!std::in_range<int>(code_cache.size())) {
		throw js::range_error{u"Cached data is too large"};
	}
	return std::make_unique<v8::ScriptCompiler::CachedData>(
		reinterpret_cast<const std::uint8_t*>(code_cache.data()),
		static_cast<int>(code_cache.size()),
		v8::ScriptCompiler::CachedData::BufferNotOwned
	);
}

auto make_code_cache_compile_options(std::span<const std::byte> code_cache) -> v8::ScriptCompiler::CompileOptions {
	return code_cache.empty() ? v8::ScriptCompiler::kNoCompileOptions : v8::ScriptCompiler::kConsumeCodeCache;
}

auto make_code_cache_rejected(std::span<const std::byte> code_cache, const v8::ScriptCompiler::Source& source) -> std::optional<bool> {
	if (code_cache.empty()) {
		return std::nullopt;
	} else {
		return source.GetCachedData()->rejected;
	}
}

auto acquire_code_cache(std::unique_ptr<v8::ScriptCompiler::CachedData> cached_data) -> js::array_buffer {
	auto byte_length = static_cast<std::size_t>(cached_data->length);
	// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
	auto* data = reinterpret_cast<std::byte*>(const_cast<std::uint8_t*>(cached_data->data));
	assert(data != nullptr);
	auto owner = std::shared_ptr<v8::ScriptCompiler::CachedData>{std::move(cached_data)};
	return js::array_buffer{js::share_block, byte_length, js::data_block::shared_pointer_type{std::move(owner), data}};
}

} // namespace js::iv8
