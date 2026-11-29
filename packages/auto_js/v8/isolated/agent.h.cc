module;
#include <cassert>
export module v8_js:isolated.agent;
import :collected_handle;
import :isolated.clock;
import :isolated.executor;
import :isolated.memory_policy;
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
		using fatal_error_callback_type = util::move_only_function<auto(const fatal_error&) noexcept -> void>;

		isolated::memory_policy::covariant memory_policy;
		clock::any_clock clock;
		std::optional<double> random_seed;
		fatal_error_callback_type on_fatal_error;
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

// An `agent_lock` is a simple holder for an `agent_host` which proves that we are executing in the
// isolate context.
export using agent_lock = isolate_lock_witness_of<agent_host, agent_remote_handle_lock, agent_collected_handle_lock>;
export template <class Environment>
using agent_lock_of = isolate_lock_witness_of<agent_host_of<Environment>, agent_remote_handle_lock, agent_collected_handle_lock>;

export template <class Type>
class agent_scoped_lock_of;

export using realm_scope = context_lock_witness_of<agent_host, agent_remote_handle_lock, agent_collected_handle_lock>;
export template <class Environment>
using realm_scope_of = context_lock_witness_of<agent_host_of<Environment>, agent_remote_handle_lock, agent_collected_handle_lock>;

// Manages storage which must outlive the `agent_host`
export class agent_storage {
	public:
		explicit agent_storage(isolated::cluster& cluster);
		auto cluster() -> isolated::cluster& { return cluster_; }
		auto foreground_runner() -> platform::foreground_runner& { return foreground_runner_; }
		[[nodiscard]] auto isolate_group() const -> const v8::IsolateGroup& { return isolate_group_; }
		static auto release(std::shared_ptr<agent_storage> storage) -> void;

	private:
		using intrusive_safe_mode = boost::intrusive::link_mode<boost::intrusive::safe_link>;
		using intrusive_list_hook = boost::intrusive::list_member_hook<intrusive_safe_mode>;

		intrusive_list_hook list_hook_;
		std::reference_wrapper<isolated::cluster> cluster_;
		v8::IsolateGroup isolate_group_;
		platform::foreground_runner foreground_runner_;

	public:
		using intrusive_hook = boost::intrusive::member_hook<agent_storage, intrusive_list_hook, &agent_storage::list_hook_>;
};

// Holds a `std::weak_ptr` to an `agent_host`. On creation / destruction of the handle modifies the
// reference count in `agent_host`. When the reference count reaches zero the agent will release the
// handle it holds to itself. This scheme allows the host to sever all handles by simply releasing
// its own handle.
export class agent_handle {
	public:
		using lock = agent_lock;
		using dispose_callback_type = util::move_only_function<auto() noexcept -> void>;
		explicit agent_handle(std::nullptr_t /*null*/) noexcept {}
		agent_handle(agent_host& host, std::weak_ptr<agent_host> weak_host);
		agent_handle(const agent_handle& handle);
		agent_handle(agent_handle&&) = default;
		~agent_handle();
		auto operator=(const agent_handle&) -> agent_handle& = delete;
		auto operator=(agent_handle&&) -> agent_handle& = default;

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
		using scoped_lock = agent_scoped_lock_of<Type>;

		explicit agent_handle_of(std::nullptr_t /*null*/) noexcept : agent_handle{nullptr} {}
		agent_handle_of(agent_host_of<Type>& host, std::weak_ptr<agent_host> weak_host) :
				agent_handle{host, std::move(weak_host)} {}

		template <class... Args, std::invocable<lock, Args...> Task>
		auto schedule(Task task, Args... args) const -> void;

		// Locks the agent's isolate in the current thread, if it can be done without waiting.
		// `std::unexpected{true}` - agent is busy
		// `std::unexpected{false}` - agent is gone
		auto try_lock() const -> std::expected<scoped_lock, bool>;
};

export template <class Type>
agent_handle_of(agent_host_of<Type>&) -> agent_handle_of<Type>;

// Generic client storage, stored along with `agent_host`. If a value is stored (via `emplace`) then
// `destroy` must be explicitly invoked before the destructor.
template <class Type>
class agent_host_environment : util::non_copyable {
	public:
		agent_host_environment() = default;
		~agent_host_environment();

		agent_host_environment(const agent_host_environment&) = delete;
		auto operator=(const agent_host_environment&) -> agent_host_environment& = delete;

		auto destroy() noexcept -> void { instance_.reset(); }
		auto emplace(auto&&... args) -> void { instance_.emplace(std::forward<decltype(args)>(args)...); }
		auto operator*() -> auto& { return instance_.value(); }
		auto operator*() const -> auto& { return instance_.value(); }

	private:
		std::optional<Type> instance_;
};

// Directly manages an isolate. If someone has a reference to this then it probably means the
// isolate is locked and entered.
export class agent_host
		: util::non_moveable,
			public std::enable_shared_from_this<agent_host> {
	public:
		explicit agent_host(std::shared_ptr<agent_storage> storage, behavior_params params);
		virtual ~agent_host();

		auto autorelease_pool() -> util::autorelease_pool& { return autorelease_pool_; }
		auto begin_tick() -> void;
		auto clock(this auto& self) -> auto& { return self.clock_.at(0); }
		auto executor() -> auto& { return executor_; }
		auto make_context() -> v8::Local<v8::Context>;
		auto make_remote_handle_lock(isolate_lock_witness lock) -> remote_handle_lock;
		auto scratch_context() -> v8::Local<v8::Context>;
		auto storage() -> auto& { return storage_; }
		auto take_random_seed() -> std::optional<double>;
		auto task_runner(v8::TaskPriority priority) -> std::shared_ptr<v8::TaskRunner>;

		static auto abandon_for_fatal(const std::shared_ptr<agent_host>& host, const fatal_error& error) noexcept -> void;
		static auto get_current(v8::Isolate* isolate) -> agent_host&;
		constexpr static auto uses_recovery_frame = true;

	protected:
		auto destroy_handles(util::function_ref<auto(isolate_lock_witness)->void> destroy) -> void;

	private:
		friend class agent_handle;
		auto remote_expiration_callback(expired_remote_type remote) noexcept -> void;

		// Order matters for these members
		std::shared_ptr<agent_storage> storage_;
		isolated::executor executor_;
		isolated::memory_policy::covariant memory_policy_;

		// Order doesn't really matter
		bool should_give_seed_{};
		// `std::array<T, 1>` is workaround for this gcc ICE
		// /workspace/packages/auto_js/v8/isolated/agent.cc:69:48: internal compiler error: Segmentation fault
		//    69 |                 random_seed_{params.random_seed} {
		// [...]
		// 0x8ddcd8 is_really_empty_class(tree_node*, bool)
		//         /gcc-out/../gcc/gcc/cp/class.cc:9510
		std::array<clock::any_clock, 1> clock_;
		util::atomic_shared_ptr<agent_host> self_handle_;
		remote_handle_list remote_handle_list_;
		agent_handle::dispose_callback_type dispose_callback_;
		std::array<reset_handle_type, 1> reset_handle_callback_;
		std::atomic<unsigned> handle_count_;
		std::optional<double> random_seed_;
		util::autorelease_pool autorelease_pool_;
		v8::Global<v8::Context> scratch_context_;
		behavior_params::fatal_error_callback_type on_fatal_error_;
};

// Host which also manages client storage
export template <class Type>
class agent_host_of : public agent_host {
	public:
		using agent_host::agent_host;
		agent_host_of(const agent_host_of&) = delete;
		~agent_host_of() override;
		auto operator=(const agent_host_of&) -> agent_host_of& = delete;

		auto environment(this auto& self) -> auto& { return *self.environment_; }
		auto initialize_environment(auto&&... args) -> void;
		explicit operator agent_handle_of<Type>() { return agent_handle_of<Type>{*this, weak_from_this()}; }

	private:
		agent_host_environment<Type> environment_;
};

// Storage owned by `agent_scoped_lock_of`. It is a base class so that it is initialized before the
// witness, which refers to it.
struct agent_lock_storage {
		explicit agent_lock_storage(std::shared_ptr<agent_host> host) :
				host_{std::move(host)},
				isolate_lock_{host_->executor().isolate()} {}
		agent_lock_storage(std::shared_ptr<agent_host> host, v8::Locker locker) :
				host_{std::move(host)},
				isolate_lock_{host_->executor().isolate(), std::move(locker)} {}

		// Order matters for these members
		std::shared_ptr<agent_host> host_;
		isolate_execution_lock isolate_lock_;
};

// An `agent_lock_of` which owns the isolate lock and holds the host alive.
export template <class Type>
class agent_scoped_lock_of : agent_lock_storage, public agent_lock_of<Type> {
	public:
		agent_scoped_lock_of(std::shared_ptr<agent_host_of<Type>> host, v8::Locker locker) :
				agent_lock_storage{std::move(host), std::move(locker)},
				agent_lock_of<Type>{this->isolate_lock_, static_cast<agent_host_of<Type>&>(*this->host_)} {}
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
auto agent_handle_of<Type>::try_lock() const -> std::expected<scoped_lock, bool> {
	if (auto host = lock_host()) {
		auto locker = v8::Locker{v8::Locker::TryLock{}, host->executor().isolate()};
		if (locker.OwnsLock()) {
			return std::expected<scoped_lock, bool>{std::in_place, std::static_pointer_cast<agent_host_of<Type>>(std::move(host)), std::move(locker)};
		}
		// Busy, try again from the scheduler
		return std::unexpected{true};
	}
	// Agent is gone
	return std::unexpected{false};
}

template <class Type>
agent_host_environment<Type>::~agent_host_environment() {
	assert(!instance_);
	if (instance_) {
		std::unreachable();
	}
}

template <class Type>
agent_host_of<Type>::~agent_host_of() {
	destroy_handles(util::function_ref{[ & ](isolate_lock_witness /*lock*/) -> void { environment_.destroy(); }});
}

template <class Type>
auto agent_host_of<Type>::initialize_environment(auto&&... args) -> void {
	environment_.emplace(std::forward<decltype(args)>(args)...);
}

} // namespace js::iv8::isolated
