module isolated_vm;
import :support.callback;
import :support.cast;
import :support.lock;
import :value;
import auto_js;

namespace isolated_vm {
using namespace js;

auto local_for_prototype::make(const basic_lock& lock, runtime_callback_data_allocated_type data, int length) -> local_of<function_prototype_tag> {
	auto witness = unwrap_lock_witness(lock);
	auto [ v8_callback, v8_data ] = make_function_callback(witness, std::move(data));
	auto v8_function = v8::FunctionTemplate::New(witness.isolate(), v8_callback, v8_data, {}, length, v8::ConstructorBehavior::kThrow);
	return cast_out(v8_function);
}

auto local_for_prototype::make(const basic_lock& lock, runtime_callback_data_span_type data, int length) -> local_of<function_prototype_tag> {
	auto witness = unwrap_lock_witness(lock);
	auto [ v8_callback, v8_data ] = make_function_callback(witness, data);
	auto v8_function = v8::FunctionTemplate::New(witness.isolate(), v8_callback, v8_data, {}, length, v8::ConstructorBehavior::kThrow);
	return cast_out(v8_function);
}

auto local_for_prototype::make(const basic_lock& lock, runtime_callback_type callback, int length) -> local_of<function_prototype_tag> {
	auto witness = unwrap_lock_witness(lock);
	auto v8_data = v8::External::New(witness.isolate(), reinterpret_cast<void*>(callback), v8::ExternalPointerTypeTag{});
	auto v8_function = v8::FunctionTemplate::New(witness.isolate(), addon_function_trampoline, v8_data, {}, length, v8::ConstructorBehavior::kThrow);
	return cast_out(v8_function);
}

} // namespace isolated_vm
