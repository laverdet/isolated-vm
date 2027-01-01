module;
#include <cassert>
export module v8_js:platform.foreground_scheduler;
import :lock;
import :platform.scheduler;
import :platform.thread_cache;
import std;
import util;
import v8;

namespace js::iv8::platform {

// Reserve 64kb of stack space for JavaScript invoking into C++
constexpr auto reserved_native_stack_size = 64UL << 10;

inline thread_local const void* current_foreground_scheduler = nullptr;

template <class Queue>
struct foreground_storage : scheduler_storage<Queue> {
		std::thread::id active;
		v8::Isolate* isolate = nullptr;
};

// Dispatches tasks from a queue to one active foreground thread at a time. A suspended thread
// releases the queue so another thread from the cache can take over.
export template <class Queue>
class foreground_scheduler : public scheduler_of<Queue, foreground_storage<Queue>> {
	private:
		using storage_type = foreground_storage<Queue>;
		using scheduler_type = scheduler_of<Queue, storage_type>;
		using typename scheduler_type::task_entry_type;
		friend scheduler_type;

	public:
		foreground_scheduler(thread_cache& cache, util::cpu_time_accumulator& cpu_time, const util::thread::name_hint& thread_name) :
				scheduler_type{cache},
				cpu_time_{cpu_time},
				thread_name_{thread_name} {}
		foreground_scheduler(const foreground_scheduler&) = delete;
		~foreground_scheduler();
		auto operator=(const foreground_scheduler&) -> foreground_scheduler& = delete;

		[[nodiscard]] auto is_this_thread() const -> bool { return current_foreground_scheduler == this; }
		auto initialize(v8::Isolate* isolate, util::inplace_stop_token executor_stop_token) -> void;
		auto join() -> void;
		auto reset() -> void;
		auto signal(std::invocable<Queue&> auto operation) -> void;
		auto suspend(std::invocable auto operation) -> decltype(auto);

	private:
		[[nodiscard]] auto thread_name() const -> const util::thread::name_hint& { return thread_name_; }
		static auto activate(storage_type& storage) -> bool;
		auto spawn(storage_type& storage) -> void;
		auto run(auto& lock, runner_thread& thread, util::inplace_stop_token stop_token) -> void;

		std::reference_wrapper<util::cpu_time_accumulator> cpu_time_;
		util::inplace_stop_token executor_stop_token_;
		util::thread::name_hint thread_name_;
};

// ---

template <class Queue>
foreground_scheduler<Queue>::~foreground_scheduler() {
	assert(!is_this_thread());
	this->terminate();
	join();
}

template <class Queue>
auto foreground_scheduler<Queue>::initialize(v8::Isolate* isolate, util::inplace_stop_token executor_stop_token) -> void {
	executor_stop_token_ = executor_stop_token;
	this->storage().write()->isolate = isolate;
}

template <class Queue>
auto foreground_scheduler<Queue>::join() -> void {
	// Wait for sibling threads, but not this one
	const auto remaining = is_this_thread() ? 1U : 0U;
	auto lock = this->storage().read_waitable([ = ](const storage_type& storage) -> bool {
		return storage.threads <= remaining;
	});
	lock.wait();
}

template <class Queue>
auto foreground_scheduler<Queue>::reset() -> void {
	this->storage().write()->isolate = nullptr;
}

template <class Queue>
auto foreground_scheduler<Queue>::signal(std::invocable<Queue&> auto operation) -> void {
	auto lock = this->storage().write_notify(scheduler_type::has_tasks);
	operation(lock->queue);
	if (lock->active == std::thread::id{}) {
		spawn(*lock);
	}
}

template <class Queue>
auto foreground_scheduler<Queue>::suspend(std::invocable auto operation) -> decltype(auto) {
	assert(is_this_thread());
	{
		auto lock = this->storage().write_waitable(scheduler_type::has_tasks);
		if (lock->active == std::this_thread::get_id()) {
			lock->active = {};
			if (!lock->queue.empty()) {
				spawn(*lock);
			}
		}
	}
	return operation();
}

template <class Queue>
auto foreground_scheduler<Queue>::activate(storage_type& storage) -> bool {
	const auto this_thread = std::this_thread::get_id();
	if (storage.active == std::thread::id{}) {
		storage.active = this_thread;
		return true;
	} else {
		return storage.active == this_thread;
	}
}

template <class Queue>
auto foreground_scheduler<Queue>::spawn(storage_type& storage) -> void {
	auto thread = this->request_thread(storage, thread_cache::request_kind::hard);
	assert(thread != std::thread::id{});
	storage.active = thread;
}

template <class Queue>
auto foreground_scheduler<Queue>::run(auto& lock, runner_thread& thread, util::inplace_stop_token stop_token) -> void {
	const auto scope_current_scheduler = util::scope_stack{current_foreground_scheduler, static_cast<const void*>(this)};
	while (!stop_token.stop_requested() && activate(*lock)) {
		if (auto task = this->wait_for_task(lock, thread)) {
			if (auto* isolate = lock->isolate; isolate == nullptr) {
				this->run_task(lock, *std::move(task), [ & ](util::inplace_stop_token token, task_entry_type& task) {
					auto accumulator = util::cpu_time_accumulator::scope{cpu_time_};
					task(token);
				});
			} else {
				this->run_task(lock, *std::move(task), [ & ](util::inplace_stop_token token, task_entry_type& task) {
					auto accumulator = util::cpu_time_accumulator::scope{cpu_time_};
					auto isolate_lock = isolate_execution_lock(isolate);
					isolate->SetStackLimit(util::thread_stack_bounds::get().low + reserved_native_stack_size);
					task(token);
					if (!token.stop_requested() && !executor_stop_token_.stop_requested()) {
						isolate->PerformMicrotaskCheckpoint();
					}
				});
			}
		} else if (task.error()) {
			break;
		}
	}
	if (lock->active == std::this_thread::get_id()) {
		lock->active = {};
		// nb: Reassigned by the cache at the same time new work was assigned
		if (!stop_token.stop_requested() && !lock->queue.empty()) {
			spawn(*lock);
		}
	}
	if (auto* isolate = lock->isolate) {
		isolate->DiscardThreadSpecificMetadata();
	}
}

} // namespace js::iv8::platform
