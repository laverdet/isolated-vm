export module v8_js:platform.worker_runner;
import :platform.task;
import :platform.task_queue;
import :platform.thread_cache;
import :platform.worker_scheduler;
import std;
import util;
import v8;

namespace js::iv8::platform {

// Worker runner queue shared by the whole platform (multi-cluster)
template <class Task>
class workers_task_queue {
	public:
		using clock_type = std::chrono::steady_clock;
		using task_entry_type = Task;
		using queue_type = std::queue<task_entry_type>;
		using delayed_queue_type = delayed_task_queue<task_entry_type>;
		using delayed_entry_type = delayed_queue_type::value_type;

		[[nodiscard]] auto empty() const -> bool { return tasks_.empty(); }
		auto flush(clock_type::time_point now) -> clock_type::time_point;
		auto front() -> task_entry_type&;
		auto pop() -> void { tasks_.pop(); }
		auto push_delayed(delayed_entry_type task) -> void;
		auto push(v8::TaskPriority priority, task_entry_type task) -> void;

	private:
		util::segmented_priority_queue<queue_type, priority_count> tasks_;
		delayed_queue_type delayed_tasks_;
};

// Worker task runner. Combines scheduler and task queue.
export template <std::constructible_from<task_type> Task = invocable_task>
class worker_runner {
	private:
		using queue_type = workers_task_queue<Task>;
		using scheduler_type = worker_scheduler<queue_type>;

	public:
		explicit worker_runner(thread_cache& cache) : scheduler_{cache} {}
		auto post_delayed(task_type task, steady_clock::duration duration) -> void;
		auto post(v8::TaskPriority priority, task_type task) -> void;
		[[nodiscard]] auto thread_count() const -> std::size_t { return scheduler_.thread_count(); }

	private:
		scheduler_type scheduler_;
};

// ---

// `workers_task_queue`
template <class Task>
auto workers_task_queue<Task>::flush(clock_type::time_point now) -> clock_type::time_point {
	return delayed_tasks_.flush(tasks_.at(priority_numeric_from(v8::TaskPriority::kUserVisible)), now);
}

template <class Task>
auto workers_task_queue<Task>::front() -> task_entry_type& {
	return std::ranges::find_if_not(tasks_.containers(), &queue_type::empty)->front();
}

template <class Task>
auto workers_task_queue<Task>::push_delayed(delayed_entry_type task) -> void {
	delayed_tasks_.emplace(std::move(task));
}

template <class Task>
auto workers_task_queue<Task>::push(v8::TaskPriority priority, task_entry_type task) -> void {
	tasks_.emplace(priority_numeric_from(priority), std::move(task));
}

// `worker_runner`
template <std::constructible_from<task_type> Task>
auto worker_runner<Task>::post_delayed(task_type task, steady_clock::duration duration) -> void {
	// nb: The entry is made outside of the scheduler lock, since it may inspect the posting thread
	using delayed_entry_type = queue_type::delayed_entry_type;
	auto entry = delayed_entry_type{steady_clock::now() + duration, Task{std::move(task)}};
	scheduler_.signal([ & ](queue_type& storage) -> void {
		storage.push_delayed(std::move(entry));
	});
}

template <std::constructible_from<task_type> Task>
auto worker_runner<Task>::post(v8::TaskPriority priority, task_type task) -> void {
	auto entry = Task{std::move(task)};
	scheduler_.signal([ & ](queue_type& storage) -> void {
		storage.push(priority, std::move(entry));
	});
}

} // namespace js::iv8::platform
