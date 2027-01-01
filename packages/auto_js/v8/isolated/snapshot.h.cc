export module v8_js:isolated.snapshot;
import :class_;
import :evaluation.module_record;
import :isolated.executor;
import :isolated.external_references;
import :isolated.platform;
import :lock;
import :platform.task_runner;
import :remote;
import auto_js;
import std;
import util;
import v8;

namespace js::iv8::isolated {
export class snapshot_agent;
export class snapshot_agent_storage;

// `v8::StartupData` holder which owns the snapshot blob bytes. The bytes start with a preamble
// which names the external references the blob was made with.
export class snapshot_blob : util::non_copyable {
	public:
		struct recorded_modules;

		// Wraps a blob from `CreateBlob`, taking ownership, and adds the preamble
		snapshot_blob(v8::StartupData data, const external_references& references);
		// Parses a blob made by the constructor above, which must have been made with `references`
		snapshot_blob(js::array_buffer bytes, const external_references& references);

		[[nodiscard]] auto acquire_ownership() && -> js::array_buffer { return std::move(bytes_); }
		[[nodiscard]] auto bytes() const -> std::span<const std::byte> { return std::span<const std::byte>{bytes_}; }
		[[nodiscard]] auto external_references() const -> const std::intptr_t* { return external_references_.data(); }
		[[nodiscard]] auto startup_data() const -> const v8::StartupData& { return data_; }

		// Records modules in a context which `creator` will snapshot
		static auto add_modules(context_lock_witness lock, v8::SnapshotCreator& creator, const recorded_modules& modules) -> void;
		// Claims the modules recorded in a context restored from a snapshot
		static auto claim_modules(context_lock_witness lock) -> std::optional<recorded_modules>;

	private:
		struct preamble;
		constexpr static auto magic = std::uint64_t{0x6976'6d73};

		js::array_buffer bytes_;
		v8::StartupData data_{};
		std::vector<std::intptr_t> external_references_;
};

// Modules recorded in a snapshot context, by name
struct snapshot_blob::recorded_modules {
		struct entrypoint {
				v8::Local<v8::String> name;
				v8::Local<module_record> module;
		};
		// Capability module, with the shape it was declared from
		struct capability {
				v8::Local<v8::String> name;
				v8::Local<module_record> module;
				v8::Local<v8::Value> shape;
		};

		std::vector<entrypoint> entrypoints;
		std::vector<capability> capabilities;
		std::vector<v8::Local<module_record>> warmups;
};

// `isolate_lock_witness_of` adapter
class snapshot_remote_handle_lock : public remote_handle_lock {
	public:
		snapshot_remote_handle_lock(isolate_lock_witness lock, snapshot_agent& agent);
};

// Owns the isolate and `v8::SnapshotCreator` of one snapshot. The agent lives in a single thread
// for its whole lifetime, so v8 only ever sees that thread.
export class snapshot_agent final : util::non_moveable, public isolated_platform_agent {
	public:
		struct finish_params;
		explicit snapshot_agent(external_references references, std::optional<snapshot_blob> cold = {});
		~snapshot_agent() override;

		[[nodiscard]] auto queue() const -> auto& { return queue_; }
		auto make_remote_handle_lock(isolate_lock_witness lock) -> remote_handle_lock;
		auto remote_handle_list() -> auto& { return remote_handle_list_; }
		auto run() -> std::move_only_function<auto()->void>;
		auto scratch_context() -> v8::Local<v8::Context>;

		template <class Template>
		auto class_template(const platform_isolate_lock& lock, const Template& class_template) -> v8::Local<class_template_of<typename Template::type>>;

		// `isolated::isolated_platform_agent`
		auto background_cpu_time() -> std::shared_ptr<util::cpu_time_accumulator> final { return {}; }
		auto clock_time() -> std::int64_t final;
		auto task_runner(v8::TaskPriority priority) -> std::shared_ptr<v8::TaskRunner> final;

		static auto revive(isolate_lock_witness lock) -> snapshot_agent&;

	private:
		auto evaluate_entrypoints(context_lock_witness lock, finish_params params) -> void;
		auto evaluate_warmups(context_lock_witness lock) -> void;
		auto finish(finish_params params) -> std::expected<snapshot_blob, js::error_value>;
		auto reset_class_templates() -> void { class_templates_.clear(); }
		[[nodiscard]] auto witness() const -> isolate_lock_witness { return isolate_lock_witness::make_witness(isolate_.get()); }

		v8::IsolateGroup isolate_group_;
		std::shared_ptr<snapshot_agent_storage> queue_;
		std::shared_ptr<v8::ArrayBuffer::Allocator> allocator_;
		external_references external_references_;
		std::optional<snapshot_blob> cold_;
		std::unique_ptr<v8::Isolate, dispose_isolate> isolate_;
		std::optional<v8::SnapshotCreator> creator_;
		v8::Global<v8::Context> context_;
		std::map<util::type_tag, v8::Global<v8::FunctionTemplate>> class_templates_;
		iv8::remote_handle_list remote_handle_list_;
};

struct snapshot_agent::finish_params {
		// Capability module declared in the snapshot creator, captured with its shape but not evaluated
		struct capability {
				std::u16string name;
				shared_remote<module_record> module;
				unique_remote<v8::Value> shape;
		};

		// `[ specifier, module ]`, evaluated and captured in order
		std::vector<std::pair<std::u16string, shared_remote<module_record>>> entrypoints;
		std::vector<capability> capabilities;
		std::vector<shared_remote<module_record>> warmups;
		// Link record covering every module reachable from the roots, see `module_link_record`
		std::vector<shared_remote<module_record>> modules;
		std::vector<unsigned> payload;
};

// Lock witnesses
using snapshot_isolate_lock = isolate_lock_witness_of<snapshot_agent, &snapshot_agent::revive, snapshot_remote_handle_lock>;
using snapshot_context_lock = context_lock_witness_of<snapshot_agent, &snapshot_agent::revive, snapshot_remote_handle_lock>;

// Task storage & scheduler for `snapshot_agent`
export class snapshot_agent_storage final : public platform::task_runner_of<snapshot_agent_storage> {
	public:
		using lock = snapshot_isolate_lock;
		using closed_type = std::move_only_function<auto()->void>;
		using completion_type = std::move_only_function<auto(std::expected<snapshot_blob, js::error_value>)->void>;
		using task_type = std::move_only_function<auto(const snapshot_isolate_lock&)->void>;

		auto close(closed_type closed = {}) -> void;
		auto finish(snapshot_agent::finish_params params, completion_type completion) -> void;
		template <class... Args>
		auto schedule(std::invocable<const snapshot_isolate_lock&, Args...> auto task, Args... args) -> void;

		// `platform::task_runner_of`
		auto post(platform::task_type task) -> void final;
		auto post_delayed(platform::task_type task, std::chrono::steady_clock::duration timeout) -> void final;

	private:
		friend snapshot_agent;
		struct finish_request {
				snapshot_agent::finish_params params;
				completion_type completion;
		};

		struct storage {
				std::deque<task_type> tasks;
				std::optional<finish_request> finish;
				closed_type on_closed;
				bool closed = false;
		};

		auto expire(expired_remote_type remote) noexcept -> void;
		auto push(task_type task) -> void;
		auto reset_handle() -> reset_handle_type& { return reset_handle_; }
		auto take() -> std::deque<task_type>;
		auto take_closed() -> closed_type;
		auto take_finish() -> std::optional<finish_request>;
		auto wait() -> task_type;

		util::lockable_with<storage, {.notifiable = true}> storage_;
		reset_handle_type reset_handle_{std::cw<&snapshot_agent_storage::expire>, *this};
};

// ---

template <class Template>
auto snapshot_agent::class_template(const platform_isolate_lock& lock, const Template& class_template) -> v8::Local<class_template_of<typename Template::type>> {
	using class_type = Template::type;
	auto& reference = class_templates_[ util::type_tag::of<class_type>() ];
	if (reference.IsEmpty()) {
		auto template_value = class_template_of<class_type>::make(lock, class_template);
		reference.Reset(lock.isolate(), template_value);
		return template_value;
	} else {
		return reference.Get(lock.isolate()).template As<class_template_of<class_type>>();
	}
}

template <class... Args>
auto snapshot_agent_storage::schedule(std::invocable<const snapshot_isolate_lock&, Args...> auto task, Args... args) -> void {
	push([ task = std::move(task), ... args = std::move(args) ](const snapshot_isolate_lock& lock) mutable -> void {
		task(lock, std::move(args)...);
	});
}

} // namespace js::iv8::isolated
