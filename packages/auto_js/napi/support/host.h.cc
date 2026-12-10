export module napi_js:support.host;
import :environment_fwd;
import :handle.local_of;
import std;
import v8;

namespace js::napi {

// Addressof operation
auto (*handle_addressof)(napi_value handle) noexcept -> void* = nullptr;

// Fast functions which are supported on all platforms
auto (*fast_is_false)(napi_env env, napi_value value) -> bool;
auto (*fast_is_null)(napi_env env, napi_value value) -> bool;
auto (*fast_is_true)(napi_env env, napi_value value) -> bool;
auto (*fast_is_undefined)(napi_env env, napi_value value) -> bool;

// Isolate access. In the fast case (nodejs) this returns the isolate of the current thread.
auto (*host_current_isolate)() -> v8::Isolate* = nullptr;

// Misc
auto (*host_available_parallelism)() -> unsigned = nullptr;
export auto available_parallelism() -> unsigned;

// https://github.com/nodejs/node/issues/67421
auto (*host_throw_uncaught_exception)(napi_env env, napi_value exception) -> napi_status = nullptr;

// Element access
auto (*fast_has_element)(environment_lock_witness lock, napi_value array, std::uint32_t index) -> bool = nullptr;
auto (*fast_get_element)(environment_lock_witness lock, napi_value array, std::uint32_t index) -> napi_value = nullptr;

// Extended fast functions
auto has_extended_fast_is_functions = false;
auto fast_is_array(napi_value value) -> bool;
auto fast_is_bigint(napi_value value) -> bool;
auto fast_is_function(napi_value value) -> bool;
auto fast_is_number(napi_value value) -> bool;
auto fast_is_object(napi_value value) -> bool;
auto fast_is_string(napi_value value) -> bool;

// Bug fixes
auto (*is_object_array_buffer)(napi_env env, local_of<object_tag> value) -> bool = nullptr;
auto (*is_data_block_array_buffer)(napi_env env, local_of<data_block_tag> value) -> bool = nullptr;

// Optional value inspectors. int32 & latin1 will select optimized representations, and
// shared_array_buffer is required for support of that value type.
auto (*maybe_is_number_int32)(local_of<number_tag> value) -> std::optional<bool> = nullptr;
auto (*maybe_is_string_latin1)(local_of<string_tag> value) -> std::optional<bool> = nullptr;
auto (*maybe_is_shared_array_buffer)(napi_env env, local_of<object_tag> value) -> std::optional<bool> = nullptr;

// 'ArrayBuffer' functions
auto (*maybe_array_buffer_get_backing_store)(local_of<array_buffer_tag> buffer) -> std::optional<std::shared_ptr<data_block::array_type>> = nullptr;
auto (*maybe_make_array_buffer)(js::array_buffer&& subject) -> std::optional<local_of<array_buffer_tag>> = nullptr;

// 'SharedArrayBuffer' functions
auto (*make_shared_array_buffer)(js::shared_array_buffer&& subject) -> local_of<shared_array_buffer_tag> = nullptr;
auto (*shared_array_buffer_get_byte_length)(local_of<shared_array_buffer_tag> buffer) -> std::size_t = nullptr;
auto (*shared_array_buffer_get_backing_store)(local_of<shared_array_buffer_tag> buffer) -> std::shared_ptr<data_block::array_type> = nullptr;

// 'ArrayBufferView' constructors
auto (*make_sab_data_view)(local_of<shared_array_buffer_tag> buffer, std::size_t byte_offset, std::size_t length) -> local_of<data_view_tag> = nullptr;

template <class Type>
using make_sab_typed_array_constructor =
	auto(local_of<shared_array_buffer_tag> buffer, std::size_t byte_offset, std::size_t length) -> local_of<typed_array_tag_of<Type>>;

template <class Type>
make_sab_typed_array_constructor<Type>* make_sab_typed_array_of;

template make_sab_typed_array_constructor<double>* make_sab_typed_array_of<double>;
template make_sab_typed_array_constructor<float>* make_sab_typed_array_of<float>;
template make_sab_typed_array_constructor<js::float16_t>* make_sab_typed_array_of<js::float16_t>;
template make_sab_typed_array_constructor<js::uint8_clamped_t>* make_sab_typed_array_of<js::uint8_clamped_t>;
template make_sab_typed_array_constructor<std::int16_t>* make_sab_typed_array_of<std::int16_t>;
template make_sab_typed_array_constructor<std::int32_t>* make_sab_typed_array_of<std::int32_t>;
template make_sab_typed_array_constructor<std::int64_t>* make_sab_typed_array_of<std::int64_t>;
template make_sab_typed_array_constructor<std::int8_t>* make_sab_typed_array_of<std::int8_t>;
template make_sab_typed_array_constructor<std::uint16_t>* make_sab_typed_array_of<std::uint16_t>;
template make_sab_typed_array_constructor<std::uint32_t>* make_sab_typed_array_of<std::uint32_t>;
template make_sab_typed_array_constructor<std::uint64_t>* make_sab_typed_array_of<std::uint64_t>;
template make_sab_typed_array_constructor<std::uint8_t>* make_sab_typed_array_of<std::uint8_t>;

// uv dlfcn wrappers
auto (*host_uv_dlerror)(const uv_lib_t* lib) -> const char*;
auto (*host_uv_dlopen)(const char* filename, uv_lib_t* lib) -> int;
auto (*host_uv_dlclose)(uv_lib_t* lib) -> void;
auto (*host_uv_dlsym)(uv_lib_t* lib, const char* name, void** ptr) -> int;

// Once per process, this detects the host environment (nodejs vs bun)
auto initialize_host_environment(napi_env env) -> void;

} // namespace js::napi
