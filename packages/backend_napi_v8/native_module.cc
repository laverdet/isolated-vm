module;
#include <cassert>
module backend_napi_v8;
import :lock;
import :module_;
import :native_module;
import isolated_vm;
import util;
import v8_js;

namespace backend_napi_v8 {

// `native_module_interface`
auto native_module_interface::instantiate(js::iv8::isolate_lock_witness lock) const -> v8::Local<js::iv8::module_record> {
	auto addon_lock = isolated_vm::basic_lock_implementation{lock};
	auto module = v8::Local<js::iv8::module_record>{};
	auto make = [ & ](std::span<isolated_vm::local_of<prototype_tag>> values) -> void {
		auto v8_origin = js::transfer_in<v8::Local<v8::String>>(origin, lock);
		auto v8_names = js::transfer_in<std::vector<v8::Local<v8::String>>>(registration.names(), lock);
		auto v8_values = std::bit_cast<std::span<v8::Local<v8::Template>>>(values);
		module = js::iv8::module_record::create_synthetic(lock, v8_origin, v8_names, v8_values);
	};
	registration.instantiate(addon_lock, make);
	if (module.IsEmpty()) {
		throw js::runtime_error{u"Module did not self-register"};
	}
	return module;
}

// `native_module_handle`
native_module_handle::native_module_handle(js::napi::uv_dlib lib, isolated_vm::addon::registration registration, create_native_module_options options) :
		lib_{std::move(lib)},
		interface_{.registration = registration, .origin = std::move(options.origin)} {}

auto native_module_handle::instantiate(const environment::lock& lock, realm_handle* realm) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, host_module_handle module) -> auto {
			return js::forward{host_module_handle::class_template(lock)->construct(lock, std::move(module))};
		}
	);
	if (realm == nullptr) {
		return js::forward{promise};
	}
	realm->agent().schedule(
		[ interface = interface_ ](const agent_handle::lock& lock, auto resolver) -> void {
			resolver(host_module_handle{agent_handle{*lock}, make_shared_remote(lock, interface.instantiate(lock))});
		},
		std::move(resolver)
	);
	return js::forward{promise};
}

auto native_module_handle::class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<native_module_handle>> {
	return lock->class_template(
		std::type_identity<native_module_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"NativeModule">},
			js::class_static{util::str<"create">, create},
			js::class_method{util::str<"instantiate">, std::cw<&native_module_handle::instantiate>},
		}
	);
}

auto native_module_handle::create(const environment::lock& lock, std::string filename, create_native_module_options options) -> forward_promise_type {
	if (options.suffix) {
		filename += *options.suffix;
	} else {
#if __APPLE__
		filename += ".dylib";
#elif _WIN64
		filename += ".dll";
#else
		filename += ".so";
#endif
	}
	auto [ promise, resolver ] = make_promise(
		lock,
		[ filename = std::move(filename) ](const environment::lock& lock, create_native_module_options options) -> auto {
			// The addon exports its registration, see `isolated_vm:support.initialize_fwd`
			static auto symbol_name = std::string{"isolated_vm_addon_registration_v1"};
			auto lib = js::napi::uv_dlib{filename};
			const auto* const* registration = lib.symbol<const isolated_vm::addon::registration*>(symbol_name);
			if (registration == nullptr || *registration == nullptr) {
				throw js::runtime_error{u"isolated-vm 'NativeModule' did not register"};
			}
			auto handle = native_module_handle::class_template(lock)->construct(lock, std::move(lib), **registration, std::move(options));
			return js::forward{handle};
		}
	);
	resolver(std::move(options));
	return js::forward{promise};
}

} // namespace backend_napi_v8
