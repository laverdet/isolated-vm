// `@auto_js/v8` against nodejs headers, registered with the plain nodejs addon API [`node.h`].
#include <node.h>
import auto_js;
import std;
import util;
import v8_js;
using namespace js;
namespace iv8 = js::iv8;

auto test(iv8::context_lock_witness /*lock*/, std::string message) -> std::int32_t {
	std::print("{}\n", message);
	return 123;
}

NODE_MODULE_INIT(/* exports, module, context */) {
	auto isolate_witness = iv8::isolate_lock_witness::make_witness(v8::Isolate::GetCurrent());
	auto context_witness = iv8::context_lock_witness::make_witness(isolate_witness, context);
	iv8::object_assign(
		context_witness,
		exports,
		std::tuple{
			std::pair{util::str<"test">, js::free_function{util::fn<test>}},
			std::pair{util::str<"constant">, util::str<"constant string">},
		}
	);
}
