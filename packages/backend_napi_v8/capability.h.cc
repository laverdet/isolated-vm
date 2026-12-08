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
	private:
		// Interface implemented by each kind of capability
		struct instance {
				virtual ~instance() = default;
				// Consumes the instance, moving it into the function template's callback
				[[nodiscard]] virtual auto instantiate(const agent_lock& lock) && -> v8::Local<v8::FunctionTemplate> = 0;
		};

		// `Capability.sync`
		class sync_instance final : public instance {
			public:
				sync_instance(const environment::lock& lock, js::napi::local_of<js::function_tag> callback);
				[[nodiscard]] auto instantiate(const agent_lock& lock) && -> v8::Local<v8::FunctionTemplate> final;

			private:
				class result;

				js::napi::napi_scheduler::ref scheduler_;
				js::napi::unique_remote<js::function_tag> callback_;
		};

		// `Capability.void`
		class void_instance final : public instance {
			public:
				void_instance(const environment::lock& lock, js::napi::local_of<js::function_tag> callback);
				[[nodiscard]] auto instantiate(const agent_lock& lock) && -> v8::Local<v8::FunctionTemplate> final;

			private:
				js::napi::napi_scheduler::ref scheduler_;
				js::napi::shared_remote<js::function_tag> callback_;
		};

	public:
		// The host function, which becomes a function template once instantiated in an agent
		using instance_type = util::covariant_value<instance, sync_instance, void_instance>;
		using transfer_type = js::tagged_external<capability_function_handle>;
		using forward_function_type = js::forward<js::napi::local_of<js::object_tag>>;

		explicit capability_function_handle(instance_type instance) : instance_{std::move(instance)} {}

		auto acquire() && -> instance_type;

		static auto sync(const environment::lock& lock, forward_callback_type callback) -> forward_function_type;
		static auto void_(const environment::lock& lock, forward_callback_type callback) -> forward_function_type;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<capability_function_handle>>;

	private:
		std::optional<instance_type> instance_;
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
		using export_type = std::variant<capability_function_handle::instance_type, std::u16string, std::string>;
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

} // namespace backend_napi_v8
