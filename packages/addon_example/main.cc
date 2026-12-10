// This library is a module for three hosts: nodejs [`require`], `@isolated-vm/experimental`
// [`NativeModule`] and the legacy `isolated-vm` package [`ivm.NativeModule`].
#include <napi_js_initialize.h>
import auto_js;
import isolated_vm;
import napi_js;
import std;
import util;
import v8_js;
import v8;
using namespace js;
namespace napi = js::napi;

// Written once, instantiated for each host's lock type
template <class Lock>
auto test(const Lock& /*lock*/, std::string message) -> std::int32_t {
	std::print("{}\n", message);
	return 123;
}

template <class Lock>
constexpr auto exports = std::tuple{
	std::pair{util::str<"test">, js::free_function{std::cw<test<Lock>>}},
	std::pair{util::str<"constant">, util::str<"constant string">},
};

// nodejs module
using napi_lock = napi::environment_lock_witness_of<napi::environment>;
napi::napi_js_module module_namespace{
	std::type_identity<napi::environment>{},
	[](const napi_lock& /*lock*/) -> auto { return exports<napi_lock>; }
};

// `@isolated-vm/experimental` module
isolated_vm::addon sandbox_namespace{
	std::type_identity<std::monostate>{},
	[] -> auto { return exports<isolated_vm::runtime_lock>; }
};

// Legacy `isolated-vm` module, against nodejs's v8
extern "C" auto InitForContext(v8::Isolate* isolate, v8::Local<v8::Context> context, v8::Local<v8::Object> target) -> void {
	auto isolate_witness = iv8::isolate_lock_witness::make_witness(isolate);
	auto context_witness = iv8::context_lock_witness::make_witness(isolate_witness, context);
	iv8::object_assign(context_witness, target, exports<iv8::context_lock_witness>);
}
