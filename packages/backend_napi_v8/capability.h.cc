export module backend_napi_v8:capability;
import :agent_handle;
import :environment;
import :lock;
import auto_js;
import napi_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {

// Host `CapabilityFunction` instance, created by static `Capability` factory functions
export class capability_function_handle : util::non_moveable {
	public:
		// `Capability.sync`
		class sync_binding {
			public:
				sync_binding(const environment::lock& lock, js::napi::local_of<js::function_tag> callback);
				auto invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> js::forward<v8::Local<v8::Value>>;

			private:
				class result;

				js::napi::napi_scheduler::ref scheduler_;
				js::napi::unique_remote<js::function_tag> callback_;
		};

		// `Capability.void`
		class void_binding {
			public:
				void_binding(const environment::lock& lock, js::napi::local_of<js::function_tag> callback);
				auto invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> void;

			private:
				js::napi::napi_scheduler::ref scheduler_;
				js::napi::shared_remote<js::function_tag> callback_;
		};

		// The host function, which a realm binds to a trampoline export
		using binding_type = std::variant<sync_binding, void_binding>;
		using transfer_type = js::tagged_external<capability_function_handle>;
		using forward_function_type = js::forward<js::napi::local_of<js::object_tag>>;

		explicit capability_function_handle(binding_type binding) : binding_{std::move(binding)} {}

		auto acquire() && -> binding_type;

		static auto sync(const environment::lock& lock, forward_callback_type callback) -> forward_function_type;
		static auto void_(const environment::lock& lock, forward_callback_type callback) -> forward_function_type;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<capability_function_handle>>;

	private:
		std::optional<binding_type> binding_;
};

// `new Capability(interface)` exports, by name
using capability_export_type = std::variant<
	js::tagged_external<capability_function_handle>,
	std::u16string,
	std::string>;
export using capability_interface_type =
	js::dictionary<js::dictionary_tag, js::string_t, capability_export_type>;

// Host `Capability` instance: a module interface which a realm instantiates as a module, named by
// the key it is given to `createRealm` under. Used once.
export class capability_handle : util::non_moveable {
	public:
		using export_type = std::variant<capability_function_handle::binding_type, std::u16string, std::string>;
		using exports_type = std::vector<std::pair<js::string_t, export_type>>;
		using transfer_type = js::tagged_external<capability_handle>;

		explicit capability_handle(capability_interface_type capability_interface);

		auto acquire() && -> exports_type;

		static auto construct(capability_interface_type capability_interface) {
			return util::elide{std::in_place, util::constructor<capability_handle>, std::move(capability_interface)};
		}
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<capability_handle>>;

	private:
		std::optional<exports_type> exports_;
};

// Host functions bound in one realm, held in a context embedder data slot. Capability exports are
// stateless trampolines, one per kind, whose callback data is an index into this table.
export class capability_bindings {
	public:
		auto bind(const js::iv8::isolated::platform_isolate_lock& lock, capability_function_handle::binding_type binding) -> v8::Local<v8::FunctionTemplate>;
		[[nodiscard]] auto empty() const -> bool { return sync_.empty() && void_.empty(); }
		auto reserve(std::size_t sync_count, std::size_t void_count) -> void {
			sync_.reserve(sync_count);
			void_.reserve(void_count);
		}

		static auto install(const agent_lock& lock, v8::Local<v8::Context> context, capability_bindings bindings) -> void;
		static auto get(const realm_scope& lock) -> const capability_bindings&;

		[[nodiscard]] auto sync_binding(std::size_t index) const -> const auto& { return sync_.at(index); }
		[[nodiscard]] auto void_binding(std::size_t index) const -> const auto& { return void_.at(index); }

	private:
		// `kDebugIdIndex` is 0
		constexpr static auto embedder_data_index = 1;

		std::vector<capability_function_handle::sync_binding> sync_;
		std::vector<capability_function_handle::void_binding> void_;
};

// Trampolines for each kind of capability function
auto sync_trampoline(const realm_scope& lock, js::rest rest, js::forward<js::iv8::callback_info, js::vector_tag> arguments) -> js::forward<v8::Local<v8::Value>>;
auto void_trampoline(const realm_scope& lock, js::rest rest, js::forward<js::iv8::callback_info, js::vector_tag> arguments) -> void;

// Trampolines, by kind, for `external_references`
export constexpr auto capability_trampolines = js::tagged_tuple{
	js::dictionary_tag{},
	std::pair{util::str<"sync">, js::free_function{std::cw<&sync_trampoline>}},
	std::pair{util::str<"void">, js::free_function{std::cw<&void_trampoline>}},
};

} // namespace backend_napi_v8
