module;
#include <unicode/udata.h>
module backend_napi_v8;
import :icu;
import std;
import util;

namespace backend_napi_v8 {
namespace {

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

} // namespace

auto initialize_icu_data() -> void {
	// Once per process, since ICU cannot undispose
	[[maybe_unused]] const static auto mapping = load_icu_data();
}

} // namespace backend_napi_v8
