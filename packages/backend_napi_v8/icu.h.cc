export module backend_napi_v8:icu;

namespace backend_napi_v8 {

// Loads the full ICU data file shipped next to this library, `icudtl.dat`, once per process
export auto initialize_icu_data() -> void;

} // namespace backend_napi_v8
