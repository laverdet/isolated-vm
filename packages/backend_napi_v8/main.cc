#include <ada.h>
#include <napi_js_initialize.h>
import auto_js;
import backend_napi_v8;
import napi_js;
import std;
import util;
import v8_js;
using namespace backend_napi_v8;

// Sanity check ensuring that, at least in principle, `js::transfer` can directly transfer from
// runtime to runtime without intermediates.
auto check_transfer(
	const environment::lock& napi_lock,
	napi_value napi_local,
	js::iv8::context_lock_witness v8_lock,
	v8::Local<v8::Value> v8_local
) -> void {
	[[maybe_unused]] auto yy = js::transfer_out_strict<std::span<const std::uint8_t>>(v8_local.As<v8::Uint8Array>(), v8_lock);
	std::ignore = js::transfer<napi_value>(v8_local, std::forward_as_tuple(v8_lock), std::forward_as_tuple(napi_lock));
	std::ignore = js::transfer<v8::Local<v8::Value>>(napi_local, std::forward_as_tuple(napi_lock), std::forward_as_tuple(v8_lock));
}

// Initialize this module
js::napi::napi_js_module module_namespace{
	std::in_place_type<environment>,
	[](const environment::lock& lock) -> auto {
		initialize_icu_data();
		// 2mb limit on parsed URLs. For `data:` URLs we could parse in JS if we wanted.
		ada::set_max_input_length(2 << 20);
		return std::tuple{
			std::in_place,
			std::pair{util::str<"Agent">, js::forward{agent_handle_value::class_template(lock)}},
			std::pair{util::str<"Capability">, js::forward{capability_handle::class_template(lock)}},
			std::pair{util::str<"Module">, js::forward{module_handle::class_template(lock)}},
			std::pair{util::str<"NativeModule">, js::forward{native_module_handle::class_template(lock)}},
			std::pair{util::str<"Realm">, js::forward{realm_handle::class_template(lock)}},
			std::pair{util::str<"Script">, js::forward{script_handle::class_template(lock)}},
			std::pair{util::str<"SnapshotCreator">, js::forward{snapshot_handle_value::class_template(lock)}},
			std::pair{util::str<"steadyClockTime">, js::free_function{std::cw<&agent_handle_value::steady_clock_time>}},
		};
	}
};
