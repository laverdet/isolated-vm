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

// Kinds of capability function, in slot order
enum class capability_kind : std::uint8_t {
	async,
	sync,
	void_,
};

// Host `CapabilityFunction` instance, created by static `Capability` factory functions
class capability_function_handle : util::non_moveable {
	public:
		// A host callback and the scheduler which runs it, once a realm binds it to a trampoline export.
		// TODO: Bindings keep the event loop alive.
		class abstract_binding {
			protected:
				~abstract_binding() = default;

			public:
				abstract_binding(capability_kind kind, const environment::lock& lock, js::napi::shared_remote<js::function_tag> callback);
				abstract_binding(abstract_binding&&) = default;

				[[nodiscard]] auto kind() const -> capability_kind { return kind_; }

			protected:
				[[nodiscard]] auto callback() const -> auto& { return callback_; }
				[[nodiscard]] auto scheduler() const -> auto& { return *scheduler_; }

			private:
				js::napi::napi_scheduler::ref scheduler_;
				js::napi::shared_remote<js::function_tag> callback_;
				capability_kind kind_;
		};

		// `Capability.sync`
		class sync_binding final : public abstract_binding {
			public:
				sync_binding(const environment::lock& lock, js::napi::shared_remote<js::function_tag> callback) :
						abstract_binding{capability_kind::sync, lock, std::move(callback)} {}
				auto invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> void;

			private:
				class result;
		};

		// `Capability.void`
		class void_binding final : public abstract_binding {
			public:
				void_binding(const environment::lock& lock, js::napi::shared_remote<js::function_tag> callback) :
						abstract_binding{capability_kind::void_, lock, std::move(callback)} {}
				auto invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> void;
		};

		// `Capability.async`
		class async_binding final : public abstract_binding {
			public:
				async_binding(const environment::lock& lock, js::napi::shared_remote<js::function_tag> callback) :
						abstract_binding{capability_kind::async, lock, std::move(callback)} {}
				auto invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> void;

			private:
				class result;
		};

		using binding_type = util::covariant_value<abstract_binding, void_binding, sync_binding, async_binding>;

	private:
		// The host function before a realm binds it. Each kind binds to its own binding.
		class abstract_function {
			protected:
				~abstract_function() = default;

			public:
				explicit abstract_function(js::napi::shared_remote<js::function_tag> callback) : callback_{std::move(callback)} {}

				[[nodiscard]] virtual auto kind() const -> capability_kind = 0;
				virtual auto bind(const environment::lock& lock) && -> binding_type = 0;

			protected:
				// Takes the callback, for `bind`
				[[nodiscard]] auto callback() && { return std::move(callback_); }

			private:
				js::napi::shared_remote<js::function_tag> callback_;
		};

		// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
		class async_function final : public abstract_function {
			public:
				using abstract_function::abstract_function;
				[[nodiscard]] auto kind() const -> capability_kind final { return capability_kind::async; }
				auto bind(const environment::lock& lock) && -> binding_type final;
		};

		// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
		class sync_function final : public abstract_function {
			public:
				using abstract_function::abstract_function;
				[[nodiscard]] auto kind() const -> capability_kind final { return capability_kind::sync; }
				auto bind(const environment::lock& lock) && -> binding_type final;
		};

		// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
		class void_function final : public abstract_function {
			public:
				using abstract_function::abstract_function;
				[[nodiscard]] auto kind() const -> capability_kind final { return capability_kind::void_; }
				auto bind(const environment::lock& lock) && -> binding_type final;
		};

	public:
		using function_type = util::covariant_value<abstract_function, async_function, sync_function, void_function>;
		using transfer_type = js::tagged_external<capability_function_handle>;
		using forward_function_type = js::forward<js::napi::local_of<js::object_tag>>;

		explicit capability_function_handle(function_type function) : function_{std::move(function)} {}

		auto acquire() && -> function_type;

		static auto async(const environment::lock& lock, forward_callback_type callback) -> forward_function_type;
		static auto sync(const environment::lock& lock, forward_callback_type callback) -> forward_function_type;
		static auto void_(const environment::lock& lock, forward_callback_type callback) -> forward_function_type;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<capability_function_handle>>;

	private:
		std::optional<function_type> function_;
};

// Host functions of a capability module, by export name. `Function` is how each is represented: by
// its kind: unbound, or bound.
template <class Function>
using capability_exports_of = std::vector<std::pair<js::string_t, Function>>;

// Host `Capability` instance: a module interface which a realm instantiates as a module, named by
// the key it is given to `createRealm` under. Used once.
export class capability_handle : util::non_moveable {
	public:
		using exports_type = capability_exports_of<capability_function_handle::binding_type>;
		using shape_type = capability_exports_of<capability_kind>;
		using transfer_type = js::tagged_external<capability_handle>;
		using interface_type =
			js::dictionary<js::dictionary_tag, js::string_t, js::tagged_external<capability_function_handle>>;

		explicit capability_handle(interface_type capability_interface);

		auto acquire(const environment::lock& lock) && -> exports_type;
		[[nodiscard]] auto shape() const -> shape_type;

		static auto construct(interface_type capability_interface) {
			return util::elide{std::in_place, util::constructor<capability_handle>, std::move(capability_interface)};
		}
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<capability_handle>>;

	private:
		std::optional<capability_exports_of<capability_function_handle::function_type>> exports_;
};

// Capabilities, by module name
using named_capabilities_type = js::dictionary<js::dictionary_tag, std::u16string, js::tagged_external<capability_handle>>;

// Export names of a capability module declared in a snapshot, in slot order
using capability_interface_shape = std::vector<js::string_t>;

// Host functions bound in one realm, held in a context embedder data slot. Capability exports are
// stateless trampolines, one per kind, whose callback data is a slot in this table with the kind in
// its upper bits.
class capability_bindings {
	public:
		auto push_binding(capability_function_handle::binding_type binding) -> void;
		auto reserve(std::size_t count) -> void { bindings_.reserve(count); }
		// Binds the next slot, and makes its trampoline
		auto push_make_binding(const js::iv8::isolated::platform_isolate_lock& lock, capability_function_handle::binding_type binding) -> v8::Local<v8::FunctionTemplate>;
		[[nodiscard]] auto empty() const -> bool { return bindings_.empty(); }

		static auto install(const agent_lock& lock, v8::Local<v8::Context> context, capability_bindings bindings) -> void;
		// Trampoline template of `kind` whose callback data is `slot`
		static auto make_trampoline(const js::iv8::isolated::platform_isolate_lock& lock, capability_kind kind, std::size_t slot) -> v8::Local<v8::FunctionTemplate>;
		// Binding of the trampoline called with `arguments`, checked against the kind in its data
		static auto binding(const realm_scope& lock, const js::iv8::callback_info& arguments) -> const capability_function_handle::binding_type&;

	private:
		// `kDebugIdIndex` is 0
		constexpr static auto embedder_data_index = 1;

		std::vector<capability_function_handle::binding_type> bindings_;
};

// Synthetic module of capability exports. `bind` returns the template of each host function.
template <class Function>
auto make_capability_module(
	const js::iv8::isolated::platform_isolate_lock& lock,
	std::u16string_view name,
	capability_exports_of<Function> exports,
	auto bind
) -> v8::Local<js::iv8::module_record>;

// Invokes the `Binding` in the slot of the called trampoline
template <class Binding>
auto capability_trampoline(const realm_scope& lock, js::rest /*rest*/, js::forward<js::iv8::callback_info, js::vector_tag> arguments) -> void {
	static_cast<const Binding&>(*capability_bindings::binding(lock, *arguments)).invoke(lock, *arguments);
}

// Trampolines, by kind, for `external_references`
constexpr auto capability_trampolines = js::tagged_tuple{
	js::dictionary_tag{},
	std::pair{util::str<"async">, js::free_function{std::cw<&capability_trampoline<capability_function_handle::async_binding>>}},
	std::pair{util::str<"sync">, js::free_function{std::cw<&capability_trampoline<capability_function_handle::sync_binding>>}},
	std::pair{util::str<"void">, js::free_function{std::cw<&capability_trampoline<capability_function_handle::void_binding>>}},
};

// ---

template <class Function>
auto make_capability_module(
	const js::iv8::isolated::platform_isolate_lock& lock,
	std::u16string_view name,
	capability_exports_of<Function> exports,
	auto bind
) -> v8::Local<js::iv8::module_record> {
	auto templates = std::vector{
		std::from_range,
		exports |
			std::views::as_rvalue |
			std::views::transform([ & ](auto entry) -> std::pair<js::string_t, v8::Local<v8::Template>> {
				auto [ key, function ] = std::move(entry);
				return {std::move(key), bind(std::move(function))};
			}),
	};
	return js::iv8::module_record::create_synthetic(lock, name, std::move(templates));
}

} // namespace backend_napi_v8
