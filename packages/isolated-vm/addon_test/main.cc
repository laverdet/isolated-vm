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
	return static_cast<std::int32_t>(message.size());
}

// Thrown across the library boundary and caught by the host
template <class Lock>
auto throws(const Lock& /*lock*/, std::u16string message) -> void {
	throw js::type_error{std::move(message)};
}

template <class Lock>
constexpr auto exports = std::tuple{
	std::in_place,
	std::pair{util::str<"constant">, util::str<"constant string">},
	std::pair{util::str<"test">, js::free_function{std::cw<test<Lock>>}},
	std::pair{util::str<"throws">, js::free_function{std::cw<throws<Lock>>}},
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
