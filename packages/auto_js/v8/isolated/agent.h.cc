module;
#include <cassert>
export module v8_js:isolated.agent;
import :collected_handle;
import :isolated.clock;
import :isolated.executor;
import :isolated.memory_policy;
import :isolated.platform;
import :isolated.snapshot;
import :lock;
import :platform.delegate;
import :platform.foreground_runner;
import :recovery;
import :remote;
import boost;
import std;

namespace js::iv8::isolated {

// Forward declarations
export class cluster;
export class agent_host;
export template <class Type>
class agent_host_of;

// `agent_host` behavior parameters
export struct behavior_params {
		using fatal_error_callback_type = std::move_only_function<auto(const fatal_error&) noexcept -> void>;

		std::optional<std::u8string> name;
		isolated::memory_policy::covariant memory_policy;
		clock::any_clock clock;
		std::optional<double> random_seed;
		fatal_error_callback_type on_fatal_error;
		std::optional<snapshot_blob> snapshot;
};

// `isolate_lock_witness_of` adapters
class agent_remote_handle_lock : public remote_handle_lock {
	public:
		agent_remote_handle_lock(isolate_lock_witness lock, agent_host& agent);
};

class agent_collected_handle_lock : public collected_handle_lock {
	public:
		agent_collected_handle_lock(isolate_lock_witness lock, agent_host& agent);
};

// CPU time consumed by an agent. `std::shared_ptr` so it can be read after disposable.
export struct agent_cpu_time {
		util::cpu_time_accumulator foreground;
		util::cpu_time_accumulator background;
};

// Manages storage which must outlive the `agent_host`
export class agent_storage {
	public:
		agent_storage(isolated::cluster& cluster, const util::thread::name_hint& thread_name);
		[[nodiscard]] auto cpu_time() const -> auto& { return cpu_time_; }
		auto cluster() -> isolated::cluster& { return cluster_; }
		auto foreground_runner() -> platform::foreground_runner& { return foreground_runner_; }
		[[nodiscard]] auto isolate_group() const -> const v8::IsolateGroup& { return isolate_group_; }
		static auto release(std::shared_ptr<agent_storage> storage) -> void;

	private:
		friend isolated::cluster;
		using intrusive_safe_mode = boost::intrusive::link_mode<boost::intrusive::safe_link>;
		using intrusive_list_hook = boost::intrusive::list_member_hook<intrusive_safe_mode>;

		intrusive_list_hook list_hook_;
		std::reference_wrapper<isolated::cluster> cluster_;
		v8::IsolateGroup isolate_group_;
		std::shared_ptr<agent_cpu_time> cpu_time_;
		platform::foreground_runner foreground_runner_;
		// Used only by `cluster.cc`
		std::weak_ptr<agent_host> host_;

	public:
		using intrusive_hook = boost::intrusive::member_hook<agent_storage, intrusive_list_hook, &agent_storage::list_hook_>;
};

// Directly manages an isolate. If someone has a reference to this then it probably means the
// isolate is locked and entered.
export class agent_host
		: util::non_moveable,
			public isolated_platform_agent,
			public std::enable_shared_from_this<agent_host> {
	protected:
		explicit agent_host(std::shared_ptr<agent_storage> storage, behavior_params&& params);

	public:
		~agent_host() override;

		auto background_cpu_time() -> std::shared_ptr<util::cpu_time_accumulator> final;
		auto begin_tick() -> void;
		auto clock_time() -> std::int64_t final;
		[[nodiscard]] auto cpu_time() const -> const std::shared_ptr<agent_cpu_time>& { return storage_->cpu_time(); }
		auto executor() -> auto& { return executor_; }
		auto make_collected_handle_lock(isolate_lock_witness lock) -> collected_handle_lock;
		auto make_context() -> v8::Local<v8::Context>;
		auto make_remote_handle_lock(isolate_lock_witness lock) -> remote_handle_lock;
		auto memory_policy() -> auto& { return *memory_policy_; }
		auto scratch_context() -> v8::Local<v8::Context>;
		auto sever() -> bool;
		auto transfer_allocator() -> const std::shared_ptr<iv8::transfer_allocator>& { return transfer_allocator_; }
		auto storage() -> auto& { return storage_; }
		auto task_runner(v8::TaskPriority priority) -> std::shared_ptr<v8::TaskRunner> final;

		static auto abandon_for_fatal(const std::shared_ptr<agent_host>& host, const fatal_error& error) noexcept -> void;
		static auto get_current(v8::Isolate* isolate) -> agent_host&;
		static auto try_current(v8::Isolate* isolate) -> agent_host*;
		static auto revive(isolate_lock_witness lock) -> agent_host&;
		constexpr static auto uses_recovery_frame = true;
		using dispose_callback_type = std::move_only_function<auto() noexcept -> void>;

	protected:
		auto destroy_handles(std::function_ref<auto(isolate_lock_witness) noexcept -> void> destroy) -> void;

	private:
		friend class agent_handle;
		auto remote_expiration_callback(expired_remote_type remote) noexcept -> void;

		// Order matters for these members
		std::shared_ptr<agent_storage> storage_;
		std::optional<snapshot_blob> snapshot_;
		isolated::executor executor_;
		isolated::memory_policy::covariant memory_policy_;

		// Order doesn't really matter
		clock::any_clock clock_;
		util::atomic_shared_ptr<agent_host> self_handle_;
		remote_handle_list remote_handle_list_;
		dispose_callback_type dispose_callback_;
		reset_handle_type reset_handle_callback_;
		std::shared_ptr<iv8::transfer_allocator> transfer_allocator_;
		std::atomic<unsigned> handle_count_;
		std::optional<double> random_seed_;
		util::autorelease_pool autorelease_pool_;
		v8::Global<v8::Context> scratch_context_;
		behavior_params::fatal_error_callback_type on_fatal_error_;
		bool scratch_context_issued_ = false;
};

// An `agent_lock_of` is a simple holder for an `agent_host_of` which proves that we are executing
// in the isolate context.
export template <class Environment>
using agent_lock_of = isolate_lock_witness_of<agent_host_of<Environment>, &agent_host::revive, agent_remote_handle_lock, agent_collected_handle_lock>;
export template <class Environment>
using realm_scope_of = context_lock_witness_of<agent_host_of<Environment>, &agent_host::revive, agent_remote_handle_lock, agent_collected_handle_lock>;

// Holds a `std::weak_ptr` to an `agent_host`. On creation / destruction of the handle modifies the
// reference count in `agent_host`. When the reference count reaches zero the agent will release the
// handle it holds to itself. This scheme allows the host to sever all handles by simply releasing
// its own handle.
export class agent_handle {
	public:
		using dispose_callback_type = agent_host::dispose_callback_type;
		explicit agent_handle(std::nullptr_t /*null*/) noexcept {}
		agent_handle(agent_host& host, std::weak_ptr<agent_host> weak_host);
		agent_handle(const agent_handle& handle);
		agent_handle(agent_handle&&) = default;
		~agent_handle();
		auto operator=(const agent_handle&) -> agent_handle& = delete;
		auto operator=(agent_handle&&) -> agent_handle& = default;
		auto operator==(const agent_host& host) const -> bool;
		auto operator==(const agent_handle& handle) const -> bool;
		explicit operator bool() const;

		auto dispose(dispose_callback_type after_callback) -> void;

	protected:
		[[nodiscard]] auto lock_host() const -> std::shared_ptr<agent_host>;

	private:
		std::weak_ptr<agent_host> host_;
		bool weak_{};
};

export template <class Type>
class agent_handle_of : public agent_handle {
	public:
		using lock = agent_lock_of<Type>;

		explicit agent_handle_of(std::nullptr_t /*null*/) noexcept : agent_handle{nullptr} {}
		agent_handle_of(agent_host_of<Type>& host, std::weak_ptr<agent_host> weak_host) :
				agent_handle{host, std::move(weak_host)} {}

		template <class... Args, std::invocable<lock, Args...> Task>
		auto schedule(Task task, Args... args) const -> void;

		// If the agent can be locked without blocking, then the function is invoked with that lock. Returns `std::expected<T, bool>`
		// `std::unexpected{true}` - agent is busy
		// `std::unexpected{false}` - agent is gone
		[[nodiscard]] auto try_lock(const std::invocable<lock> auto& task) const;
};

export template <class Type>
agent_handle_of(agent_host_of<Type>&) -> agent_handle_of<Type>;

// Host which also manages client storage
export template <class Type>
class agent_host_of final : public agent_host {
	public:
		explicit agent_host_of(std::shared_ptr<agent_storage> storage, behavior_params&& params) :
				agent_host{std::move(storage), std::move(params)} {}
		agent_host_of(const agent_host_of&) = delete;
		~agent_host_of() override;
		auto operator=(const agent_host_of&) -> agent_host_of& = delete;

		auto environment(this auto& self) -> auto& { return *self.environment_; }
		auto initialize_environment(auto&&... args) -> void;
		explicit operator agent_handle_of<Type>() { return agent_handle_of<Type>{*this, weak_from_this()}; }

	private:
		std::optional<Type> environment_;
};

// ---

template <class Type>
template <class... Args, std::invocable<typename agent_handle_of<Type>::lock, Args...> Task>
auto agent_handle_of<Type>::schedule(Task task, Args... args) const -> void {
	if (auto host = lock_host()) {
		auto& scheduler = host->storage()->foreground_runner();
		scheduler.schedule_client_task(
			[](util::inplace_stop_token /*stop_token*/, const auto& host, const auto& task, auto&&... args) -> void {
				auto isolate_lock = isolate_lock_witness::make_witness(host->executor().isolate());
				auto disallow_js = iv8::isolate_throw_js_scope{isolate_lock};
				auto allocator_scope = iv8::transfer_allocator::scope{host->transfer_allocator()};
				try {
					task(lock{isolate_lock, static_cast<agent_host_of<Type>&>(*host)}, std::forward<decltype(args)>(args)...);
				} catch (const fatal_error& error) {
					agent_host::abandon_for_fatal(host, error);
				}
			},
			std::move(host),
			std::move(task),
			std::move(args)...
		);
	}
}

template <class Type>
auto agent_handle_of<Type>::try_lock(const std::invocable<lock> auto& task) const {
	using value_type = std::expected<std::invoke_result_t<decltype(task), lock>, bool>;
	if (auto host = lock_host()) {
		if (auto isolate_lock = isolate_execution_lock::try_lock(host->executor().isolate())) {
			auto metered = util::cpu_time_accumulator::scope{host->cpu_time()->foreground};
			auto disallow_js = iv8::isolate_throw_js_scope{*isolate_lock};
			auto allocator_scope = iv8::transfer_allocator::scope{host->transfer_allocator()};
			auto agent_lock = lock{*isolate_lock, static_cast<agent_host_of<Type>&>(*host)};
			auto [... result ] = util::invoke_elide_pack(task, std::cref(agent_lock));
			return value_type{std::in_place, std::move(result)...};
		}
		// Busy, try again from the scheduler
		return value_type{std::unexpect, true};
	}
	// Agent is gone
	return value_type{std::unexpect, false};
}

template <class Type>
agent_host_of<Type>::~agent_host_of() {
	destroy_handles([ & ](isolate_lock_witness /*lock*/) noexcept -> void { environment_.reset(); });
}

template <class Type>
auto agent_host_of<Type>::initialize_environment(auto&&... args) -> void {
	environment_.emplace(std::forward<decltype(args)>(args)...);
}

} // namespace js::iv8::isolated
