// npm run clean; CXX=/usr/lib/llvm-22/bin/clang++ cmake "-DCMAKE_MODULE_PATH=$(npm exec auto_js cmake-include)" -DCMAKE_BUILD_TYPE=Debug -G Ninja -B build; npm run build
// This library is both a napi module [`require`] and an `@isolated-vm/experimental` module
// [`NativeModule`].
#include <napi_js_initialize.h>
import auto_js;
import isolated_vm;
import napi_js;
import std;
import util;
using namespace js;
namespace napi = js::napi;

// Written once, instantiated for each runtime's lock type
template <class Lock>
auto test(const Lock& /*lock*/, std::string message) -> std::int32_t {
	std::print("{}\n", message);
	return 123;
}

template <class Lock>
constexpr auto exports = std::tuple{
	std::in_place,
	std::pair{util::str<"test">, js::free_function{util::fn<test<Lock>>}},
	std::pair{util::str<"constant">, util::str<"constant string">},
};

// napi module
using napi_lock = napi::environment_lock_witness_of<napi::environment>;
napi::napi_js_module module_namespace{
	std::type_identity<napi::environment>{},
	[](const napi_lock& /*lock*/) -> auto { return exports<napi_lock>; }
};

// @isolated-vm/experimental module
isolated_vm::addon sandbox_namespace{
	std::type_identity<std::monostate>{},
	[] -> auto { return exports<isolated_vm::runtime_lock>; }
};
