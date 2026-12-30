export module v8_js:evaluation.script;
import :accept;
import :evaluation.code_cache;
import :evaluation.origin;
import auto_js;
import std;
import v8;

namespace js::iv8 {

export class script : public v8::UnboundScript {
	public:
		auto run(context_lock_witness lock) -> v8::Local<v8::Value>;

		static auto create_code_cache(isolate_lock_witness lock, v8::Local<script> script) -> js::array_buffer;

		// nb: It is undocumented (and even mentions "context independent"), but the script compiler
		// actually needs a context because it can throw an error and *that* would need a context.
		static auto compile(
			context_lock_witness lock,
			auto code_string,
			source_origin source_origin,
			std::span<const std::byte> code_cache,
			std::optional<bool>& code_cache_rejected
		) -> v8::MaybeLocal<script>;
		static auto compile(
			context_lock_witness lock,
			v8::Local<v8::String> code_string,
			source_origin source_origin,
			std::span<const std::byte> code_cache,
			std::optional<bool>& code_cache_rejected
		) -> v8::MaybeLocal<script>;
};

// ---

auto script::compile(
	context_lock_witness lock,
	auto code_string,
	source_origin source_origin,
	std::span<const std::byte> code_cache,
	std::optional<bool>& code_cache_rejected
) -> v8::MaybeLocal<script> {
	auto local_code_string = js::transfer_in_strict<v8::Local<v8::String>>(std::move(code_string), lock);
	return compile(lock, local_code_string, std::move(source_origin), code_cache, code_cache_rejected);
}

} // namespace js::iv8
