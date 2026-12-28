#include <ada.h>
#include <napi_js_initialize.h>
#define U_SHOW_CPLUSPLUS_API 0
#include <unicode/udata.h>
import auto_js;
import backend_napi_v8;
import napi_js;
import std;
import util;
import v8_js;
using namespace backend_napi_v8;

// Optionally load `icudtl.dat` sidecar next to the shared library
auto load_icu_data() -> util::mmap {
	const auto self_path = util::shared_library_path(reinterpret_cast<const void*>(&load_icu_data));
	if (!self_path) {
		return {};
	}
	auto mapping = util::mmap::map(self_path->parent_path() / "icudtl.dat");
	if (!mapping) {
		return {};
	}
	auto status = U_ZERO_ERROR;
	udata_setCommonData(mapping.data(), &status);
	if (U_FAILURE(status) != 0) {
		return {};
	}
	return mapping;
}

// Loads the full ICU data file shipped next to this library, `icudtl.dat`, once per process
auto initialize_icu_data() -> void {
	// Once per process, since ICU cannot undispose
	[[maybe_unused]] const static auto mapping = load_icu_data();
}

// Sanity check ensuring that, at least in principle, `js::transfer` can directly transfer from
// host to agent without intermediates.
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
			std::pair{util::str<"Module">, js::forward{host_module_handle::class_template(lock)}},
			std::pair{util::str<"NativeModule">, js::forward{native_module_handle::class_template(lock)}},
			std::pair{util::str<"Realm">, js::forward{realm_handle::class_template(lock)}},
			std::pair{util::str<"Script">, js::forward{host_script_handle::class_template(lock)}},
			std::pair{util::str<"SnapshotCreator">, js::forward{snapshot_handle_value::class_template(lock)}},
			std::pair{util::str<"steadyClockTime">, js::free_function{std::cw<&agent_handle_value::steady_clock_time>}},
		};
	}
};
