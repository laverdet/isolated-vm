export module backend_napi_v8:module_;
import :agent_handle;
import :capability;
import :code_cache;
import :environment;
import :lock;
import :utility;
import napi_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {
export class host_module_handle;
export class realm_handle;

struct compile_module_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		cached_data_type cached_data;
		std::optional<js::iv8::source_origin> origin;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"cachedData">, &compile_module_options::cached_data},
			js::struct_member{util::str<"origin">, &compile_module_options::origin},
		};
};

struct evaluate_module_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		std::optional<forward_callback_type> on_evaluated;
		std::optional<double> timeout;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"onEvaluated">, &evaluate_module_options::on_evaluated},
			js::struct_member{util::str<"timeout">, &evaluate_module_options::timeout},
		};
};

struct module_handle_link_record {
		std::vector<js::tagged_external<host_module_handle>> modules;
		std::vector<unsigned> payload;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"modules">, &module_handle_link_record::modules},
			js::struct_member{util::str<"payload">, &module_handle_link_record::payload},
		};
};

struct remote_module_link_record {
		std::vector<js::iv8::shared_remote<js::iv8::module_record>> modules;
		std::vector<unsigned> payload;
};

// Host [nodejs] `Module` class. `agent` is the agent which compiled the module, or null for a
// snapshot creator's modules, which never enter an agent.
export class host_module_handle {
	public:
		using transfer_type = js::tagged_external<host_module_handle>;
		host_module_handle(
			agent_handle agent,
			js::iv8::shared_remote<js::iv8::module_record> module,
			std::optional<std::u16string> specifier = {},
			std::vector<js::iv8::module_request> requests = {},
			std::optional<bool> cached_data_rejected = {}
		);
		// From a module record transferred out of its agent
		host_module_handle(agent_handle agent, const realm_scope& lock, v8::Local<js::iv8::module_record> module);

		// Dereferences the module to transfer into the locked agent, which must own it
		[[nodiscard]] auto deref_in(const realm_scope& lock) const -> v8::Local<js::iv8::module_record>;

		[[nodiscard]] auto module_record() const -> auto& { return module_; }
		[[nodiscard]] auto cached_data_rejected() const -> std::optional<bool>;
		auto create_cached_data(const environment::lock& lock) -> forward_promise_type;
		auto evaluate(const environment::lock& lock, realm_handle* realm, evaluate_module_options options) -> forward_promise_type;
		auto link(const environment::lock& lock, realm_handle* realm, module_handle_link_record link_record) -> forward_promise_type;
		auto requests() -> std::vector<js::iv8::module_request>;
		auto specifier() -> std::optional<std::u16string>;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<host_module_handle>>;
		template <class Scheduler>
		static auto compile(const environment::lock& lock, Scheduler& scheduler, agent_handle agent, js::string_t source_text, compile_module_options options) -> forward_promise_type;

	private:
		static auto compile_source(const remote_scope& lock, agent_handle agent, js::string_t source_text, compile_module_options options) -> host_module_handle;

		agent_handle agent_;
		js::iv8::shared_remote<js::iv8::module_record> module_;
		std::optional<std::u16string> specifier_;
		std::vector<js::iv8::module_request> requests_;
		std::optional<bool> cached_data_rejected_;
};

// `[ name, module ]`, from `acquireModules()` of a realm or `snapshotModules()` of a snapshot creator
using named_module_type = std::tuple<std::u16string, js::iv8::shared_remote<js::iv8::module_record>>;

// Modules recorded in a snapshot, sorted by name
struct snapshot_modules_type {
		std::vector<named_module_type> modules;
		std::vector<std::pair<std::u16string, capability_interface_shape>> capabilities;
};

// Claims the entrypoints recorded in `lock.context()`, see `snapshot_blob::claim_modules`
auto acquire_snapshot_modules(const auto& lock) -> std::expected<snapshot_modules_type, js::error_value>;

// Transfer to `js::tagged_range_of` which becomes `[ name, Module ][]`
auto named_modules_result(const environment::lock& lock, agent_handle agent, std::vector<named_module_type> records);

// ---

template <class Scheduler>
auto host_module_handle::compile(
	const environment::lock& lock,
	Scheduler& scheduler,
	agent_handle agent,
	js::string_t source_text,
	compile_module_options options
) -> forward_promise_type {
	using expected_type = std::expected<host_module_handle, js::error_value>;
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, expected_type result) -> auto {
			return make_completion_record(result.transform([ & ](host_module_handle& module_) -> auto {
				return js::forward{class_template(lock)->construct(lock, std::move(module_))};
			}));
		}
	);
	scheduler.schedule(
		[](
			const Scheduler::lock& lock,
			auto resolver,
			agent_handle agent,
			js::string_t source_text,
			compile_module_options options
		) -> void {
			auto realm_lock = js::iv8::context_managed_lock{lock, lock->scratch_context()};
			auto result = js::iv8::invoke_externalized_error_scope(realm_lock, [ & ] -> host_module_handle {
				return compile_source(realm_lock, std::move(agent), std::move(source_text), std::move(options));
			});
			// The snapshot agent can't be terminated
			if constexpr (requires { lock->executor(); }) {
				if (lock->executor().is_terminated()) {
					return;
				}
			}
			if (result) {
				resolver(std::move(*result));
			}
		},
		std::move(resolver),
		std::move(agent),
		std::move(source_text),
		std::move(options)
	);
	return js::forward{promise};
}

auto acquire_snapshot_modules(const auto& lock) -> std::expected<snapshot_modules_type, js::error_value> {
	auto recorded = js::iv8::isolated::snapshot_blob::claim_modules(lock);
	if (!recorded) {
		return std::unexpected{js::error_value{js::runtime_error{u"Snapshot modules are not available"}}};
	}
	auto named = [ & ](const auto& entry) -> named_module_type {
		return {js::transfer_out_strict<std::u16string>(entry.name, lock), make_shared_remote(lock, entry.module)};
	};
	auto result = snapshot_modules_type{};
	result.modules.reserve(recorded->entrypoints.size() + recorded->capabilities.size());
	result.modules.append_range(recorded->entrypoints | std::views::transform(named));
	result.modules.append_range(recorded->capabilities | std::views::transform(named));
	result.capabilities.append_range(
		recorded->capabilities | std::views::transform([ & ](const auto& capability) -> auto {
			return std::pair{
				js::transfer_out_strict<std::u16string>(capability.name, lock),
				js::transfer_out<capability_interface_shape>(capability.shape, lock),
			};
		})
	);
	return result;
}

auto named_modules_result(const environment::lock& lock, agent_handle agent, std::vector<named_module_type> records) {
	return js::tagged_range_of{
		js::vector_tag{},
		std::views::as_rvalue(std::move(records)) |
			std::views::transform([ &lock, agent = std::move(agent) ](named_module_type record) -> auto {
				auto [ name, module ] = std::move(record);
				auto module_value = js::forward{host_module_handle::class_template(lock)->construct(lock, agent, std::move(module), name)};
				return std::tuple{std::move(name), module_value};
			}),
	};
}

} // namespace backend_napi_v8
