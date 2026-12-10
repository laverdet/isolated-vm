export module isolated_vm:support.initialize;
import :support.initialize_fwd;
import v8;

namespace isolated_vm {

inline thread_local const addon::registration* addon_registration = nullptr;

// Shared trampoline for all addon functions
export auto addon_function_trampoline(const v8::FunctionCallbackInfo<v8::Value>& info) -> void;

// Invokes the function, which should dlopen an addon. Returns the result & registration.
export inline auto subscribe_registration(auto invoke) -> auto {
	auto&& result = invoke();
	const auto* registration = std::exchange(addon_registration, nullptr);
	if (registration == nullptr) {
		throw js::runtime_error{u"isolated-vm 'NativeModule' did not register"};
	} else {
		return std::tuple{std::move(result), *registration};
	}
}

auto addon::register_addon(const registration& registration) -> void {
	addon_registration = &registration;
}

} // namespace isolated_vm
