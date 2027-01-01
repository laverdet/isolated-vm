export module backend_napi_v8:agent;
import :agent_handle;
import :module_;
import :native_module;
import :realm;
import :script.host;
import auto_js;
import napi_js;
import std;
import v8_js;

namespace backend_napi_v8 {

// External references for the runtime, trampolines, and modules
auto snapshot_external_references(std::span<const native_module_handle::transfer_type> native_modules) -> js::iv8::isolated::external_references;

// `SnapshotOptions`, passed to `Agent.create` or `SnapshotCreator.warmup`.
export struct snapshot_options {
		js::shared_span<std::uint8_t> payload;
		std::optional<native_modules_type> native_modules;

		// Construct `snapshot_blob`. Shares underlying data block with the host.
		[[nodiscard]] auto acquire_blob(const js::iv8::isolated::external_references& references) && -> js::iv8::isolated::snapshot_blob;
		[[nodiscard]] auto external_references() const -> js::iv8::isolated::external_references;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"payload">, &snapshot_options::payload},
			js::struct_member{util::str<"nativeModules">, &snapshot_options::native_modules},
		};
};

// Value held by napi
export class agent_handle_value {
	public:
		struct create_options;
		struct clock_deterministic;
		struct clock_microtask;
		struct clock_realtime;
		struct clock_system;

		using shared_cpu_time_type = std::shared_ptr<const js::iv8::isolated::agent_cpu_time>;

		agent_handle_value(agent_handle agent, shared_cpu_time_type cpu_time) :
				agent_{std::move(agent)},
				cpu_time_{std::move(cpu_time)} {}
		[[nodiscard]] auto background_time() const -> double;
		[[nodiscard]] auto foreground_time() const -> double;
		auto create_realm(const environment::lock& lock, create_realm_options options) -> forward_promise_type;
		auto compile_module(const environment::lock& lock, js::string_t source_text, compile_module_options options) -> forward_promise_type;
		auto compile_script(const environment::lock& lock, js::string_t source_text, compile_script_options options) -> forward_promise_type;
		auto dispose_async(const environment::lock& lock) -> forward_promise_type;
		auto get_heap_statistics(const environment::lock& lock) -> forward_promise_type;
		auto instantiate_runtime(const environment::lock& lock) -> forward_promise_type;
		static auto create(const environment::lock& lock, std::optional<create_options> options_optional) -> forward_promise_type;
		static auto steady_clock_time() -> double;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<agent_handle_value>>;

	private:
		agent_handle agent_;
		shared_cpu_time_type cpu_time_;
		napi::reference<promise_tag> disposed_;
};

// Clock options
struct agent_handle_value::clock_deterministic {
		js::js_clock::time_point epoch;
		double interval{};

		constexpr static auto variant = js::discriminated_alternative{util::str<"type">, util::str<"deterministic">};
		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"epoch">, &clock_deterministic::epoch},
			js::struct_member{util::str<"interval">, &clock_deterministic::interval},
		};
};

struct agent_handle_value::clock_microtask {
		std::optional<js::js_clock::time_point> epoch;

		constexpr static auto variant = js::discriminated_alternative{util::str<"type">, util::str<"microtask">};
		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"epoch">, &clock_microtask::epoch},
		};
};
struct agent_handle_value::clock_realtime {
		js::js_clock::time_point epoch;

		constexpr static auto variant = js::discriminated_alternative{util::str<"type">, util::str<"realtime">};
		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"epoch">, &clock_realtime::epoch},
		};
};

struct agent_handle_value::clock_system {
		constexpr static auto variant = js::discriminated_alternative{util::str<"type">, util::str<"system">};
		constexpr static auto struct_template = js::struct_template{};
};

// `Agent.create()` options
struct agent_handle_value::create_options {
		using clock_type = std::variant<clock_deterministic, clock_microtask, clock_realtime, clock_system>;

		std::optional<clock_type> clock;
		std::optional<double> memory_limit_bytes;
		std::optional<std::u8string> name;
		std::optional<forward_callback_type> on_catastrophic_error;
		std::optional<double> random_seed;
		std::optional<snapshot_options> snapshot;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"clock">, &create_options::clock},
			js::struct_member{util::str<"memoryLimitBytes">, &create_options::memory_limit_bytes},
			js::struct_member{util::str<"name">, &create_options::name},
			js::struct_member{util::str<"onCatastrophicError">, &create_options::on_catastrophic_error},
			js::struct_member{util::str<"randomSeed">, &create_options::random_seed},
			js::struct_member{util::str<"snapshot">, &create_options::snapshot},
		};
};

} // namespace backend_napi_v8

// Options visitors & acceptors
namespace js {
using backend_napi_v8::agent_handle_value;

template <>
struct transfer_type<agent_handle_value> : std::type_identity<js::tagged_external<agent_handle_value>> {};

} // namespace js
