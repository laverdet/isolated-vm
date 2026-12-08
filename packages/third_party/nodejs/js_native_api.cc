module;
#include "napi_js/extern.h"
// https://nodejs.org/api/n-api.html
#include <js_native_api.h>
export module nodejs:js_native_api;
import std;
// NOLINTBEGIN(misc-unused-using-decls)

template <class Result, class... Params>
constexpr auto unimplemented = [](Params...) -> Result { std::terminate(); };

export using ::napi_add_finalizer;
export using ::napi_call_function;
export using ::napi_check_object_type_tag;
export using ::napi_close_handle_scope;
export using ::napi_coerce_to_bool;
export using ::napi_coerce_to_object;
export using ::napi_coerce_to_string;
export using ::napi_create_array_with_length;
export using ::napi_create_array;
export using ::napi_create_arraybuffer;
export using ::napi_create_bigint_int64;
export using ::napi_create_bigint_uint64;
export using ::napi_create_bigint_words;
export using ::napi_create_dataview;
export using ::napi_create_date;
export using ::napi_create_double;
export using ::napi_create_error;
export using ::napi_create_external;
export using ::napi_create_function;
export using ::napi_create_int32;
export using ::napi_create_int64;
export using ::napi_create_object;
export using ::napi_create_promise;
export using ::napi_create_range_error;
export using ::napi_create_reference;
export using ::napi_create_string_latin1;
export using ::napi_create_string_utf16;
export using ::napi_create_string_utf8;
export using ::napi_create_type_error;
export using ::napi_create_typedarray;
export using ::napi_create_uint32;
export using ::napi_define_class;
export using ::napi_define_properties;
export using ::napi_delete_reference;
export using ::napi_detach_arraybuffer;
export using ::napi_get_all_property_names;
export using ::napi_get_and_clear_last_exception;
export using ::napi_get_array_length;
export using ::napi_get_arraybuffer_info;
export using ::napi_get_boolean;
export using ::napi_get_cb_info;
export using ::napi_get_dataview_info;
export using ::napi_get_date_value;
export using ::napi_get_element;
export using ::napi_has_element;
export using ::napi_get_global;
export using ::napi_get_named_property;
export using ::napi_get_new_target;
export using ::napi_get_instance_data;
export using ::napi_get_null;
export using ::napi_get_property_names;
export using ::napi_get_property;
export using ::napi_get_reference_value;
export using ::napi_get_typedarray_info;
export using ::napi_get_undefined;
export using ::napi_get_value_bigint_int64;
export using ::napi_get_value_bigint_uint64;
export using ::napi_get_value_bigint_words;
export using ::napi_get_value_bool;
export using ::napi_get_value_double;
export using ::napi_get_value_external;
export using ::napi_get_value_int32;
export using ::napi_get_value_int64;
export using ::napi_get_value_string_latin1;
export using ::napi_get_value_string_utf16;
export using ::napi_get_value_string_utf8;
export using ::napi_get_value_uint32;
export using ::napi_has_own_property;
export using ::napi_is_array;
export using ::napi_is_arraybuffer;
export using ::napi_is_dataview;
export using ::napi_is_date;
export using ::napi_is_promise;
export using ::napi_is_typedarray;
export using ::napi_new_instance;
export using ::napi_open_handle_scope;
export using ::napi_reference_ref;
export using ::napi_reference_unref;
export using ::napi_reject_deferred;
export using ::napi_resolve_deferred;
export using ::napi_run_script;
export using ::napi_set_element;
export using ::napi_set_instance_data;
export using ::napi_set_named_property;
export using ::napi_set_property;
export using ::napi_throw_error;
export using ::napi_throw_range_error;
export using ::napi_throw_type_error;
export using ::napi_throw;
export using ::napi_type_tag_object;
export using ::napi_typeof;
export using ::napi_unwrap;
export using ::napi_wrap;
#ifdef NODE_API_EXPERIMENTAL_HAS_CREATE_EXTERNAL_SHAREDARRAYBUFFER
export using ::node_api_create_external_sharedarraybuffer;
#endif
export using ::node_api_create_property_key_latin1;
export using ::node_api_create_property_key_utf16;
export using ::node_api_create_property_key_utf8;
export using ::node_api_create_syntax_error;
#ifdef NODE_API_EXPERIMENTAL_HAS_SHAREDARRAYBUFFER
export constexpr auto node_api_has_sharedarraybuffer = true;
export using ::node_api_is_sharedarraybuffer;
#else
export constexpr auto node_api_has_sharedarraybuffer = false;
export auto node_api_is_sharedarraybuffer(napi_env, napi_value, bool*) -> napi_status {
	std::terminate();
};
#endif
export using ::node_api_throw_syntax_error;

// NOLINTEND(misc-unused-using-decls)
