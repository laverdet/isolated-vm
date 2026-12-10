export module isolated_vm:support.initialize;
import :support.initialize_fwd;
import v8;

namespace isolated_vm {

// Shared trampoline for all addon functions
export auto addon_function_trampoline(const v8::FunctionCallbackInfo<v8::Value>& info) -> void;

} // namespace isolated_vm
