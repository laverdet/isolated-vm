export module backend_napi_v8:native_module;
import :realm;
import auto_js;
import isolated_vm;
import napi_js;
import nodejs;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {

struct create_native_module_options {
		std::u16string origin;
		std::optional<std::string> suffix;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"origin">, &create_native_module_options::origin},
			js::struct_member{util::str<"suffix">, &create_native_module_options::suffix},
		};
};

struct native_module_interface {
		isolated_vm::addon::registration registration;
		std::u16string origin;

		[[nodiscard]] auto instantiate(js::iv8::isolate_lock_witness lock) const -> v8::Local<js::iv8::module_record>;
};

export class native_module_handle {
	public:
		using transfer_type = js::tagged_external<native_module_handle>;

		explicit native_module_handle(js::napi::uv_dlib lib, isolated_vm::addon::registration registration, create_native_module_options options);

		[[nodiscard]] auto interface() const -> auto& { return interface_; }
		auto instantiate(const environment::lock& lock, realm_handle* realm) -> forward_promise_type;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<native_module_handle>>;
		static auto create(const environment::lock& lock, std::string filename, create_native_module_options options) -> forward_promise_type;

	private:
		js::napi::uv_dlib lib_;
		native_module_interface interface_;
};

// `nativeModules` option of `Agent.create`, `SnapshotCreator.create`, and `SnapshotCreator.warmup`
using native_modules_type = std::vector<native_module_handle::transfer_type>;

} // namespace backend_napi_v8
