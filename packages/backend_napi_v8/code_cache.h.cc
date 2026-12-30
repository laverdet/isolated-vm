export module backend_napi_v8:code_cache;
import :environment;
import auto_js;
import napi_js;
import std;
import v8_js;

namespace backend_napi_v8 {

// Bytes of the `cachedData` compiler option, which is a `Uint8Array`. The result refers to
// `cached_data`.
using cached_data_type = std::optional<js::shared_span<std::uint8_t>>;
auto consume_cached_data(const cached_data_type& cached_data) -> std::span<const std::byte>;

// `make_promise` dispatch for `createCachedData()` on the host, which resolves to a `Uint8Array`
using host_cached_data_type = js::forward<js::napi::local_of<js::typed_array_tag_of<std::uint8_t>>>;
auto make_host_cached_data(const environment::lock& lock, js::array_buffer code_cache) -> host_cached_data_type;

// ---

auto consume_cached_data(const cached_data_type& cached_data) -> std::span<const std::byte> {
	if (cached_data) {
		return std::span<const std::byte>{cached_data->block()};
	} else {
		return {};
	}
}

auto make_host_cached_data(const environment::lock& lock, js::array_buffer code_cache) -> host_cached_data_type {
	auto size = code_cache.byte_length();
	auto buffer = js::transfer_in_strict<js::napi::local_of<js::array_buffer_tag>>(std::move(code_cache), lock);
	return js::forward{js::napi::local_of<js::typed_array_tag_of<std::uint8_t>>::make(lock, buffer, 0, size)};
}

} // namespace backend_napi_v8
