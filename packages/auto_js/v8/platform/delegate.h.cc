export module v8_js:platform.delegate;
import :platform.task;
import :platform.thread_cache;
import :platform.worker_runner;
import std;
import util;
import v8;

namespace js::iv8::platform {

// Ensures that exactly one platform is registered at a time, since it is shared for the whole
// process. This should be held by each cluster (maybe many per process).
export class platform_handle {
	public:
		template <class Delegate>
		static auto acquire(auto&&... args) -> platform_handle;

		~platform_handle();
		platform_handle(platform_handle&&) = default;
		platform_handle(const platform_handle&) = default;
		auto operator=(platform_handle&&) -> platform_handle& = default;
		auto operator=(const platform_handle&) -> platform_handle& = default;

		template <class Delegate>
		[[nodiscard]] auto get() const -> Delegate& { return *static_cast<Delegate*>(get(util::type_tag::of<Delegate>())); }
		[[nodiscard]] auto shared() const -> auto& { return platform_; }

	private:
		using make_type = std::function_ref<auto()->std::shared_ptr<void>>;
		platform_handle(util::type_tag type, make_type make);

		[[nodiscard]] auto get(util::type_tag type) const -> void*;

		std::shared_ptr<void> platform_;
};

// Register platform delegate with v8
export class initialization_delegate : util::non_copyable {
	public:
		explicit initialization_delegate(v8::Platform* implementation);
		~initialization_delegate();
};

// Handles background jobs / tasks
export template <class Task = invocable_task>
class background_worker_delegate : virtual public v8::Platform {
	public:
		explicit background_worker_delegate(thread_cache& cache) : worker_runner_{cache} {}
		auto NumberOfWorkerThreads() -> int override;

	protected:
		auto CreateJobImpl(v8::TaskPriority priority, std::unique_ptr<v8::JobTask> job_task, const v8::SourceLocation& location) -> std::unique_ptr<v8::JobHandle> override;
		auto PostTaskOnWorkerThreadImpl(v8::TaskPriority priority, std::unique_ptr<v8::Task> task, const v8::SourceLocation& location) -> void override;
		auto PostDelayedTaskOnWorkerThreadImpl(v8::TaskPriority priority, std::unique_ptr<v8::Task> task, double delay_in_seconds, const v8::SourceLocation& location) -> void override;

	private:
		worker_runner<Task> worker_runner_;
};

// Entropy source. This is used for both the page allocator, context RNG seed, maybe others.
class entropy_delegate_initializer : util::non_copyable {
	public:
		// Initializer is kept separate only so that `v8::V8::SetEntropySource` isn't implemented in a
		// template
		explicit entropy_delegate_initializer(v8::EntropySource source);
		~entropy_delegate_initializer();

		static auto fill_random_bytes(unsigned char* buffer, std::size_t length) -> bool;
};

export template <class Delegate>
class platform_entropy_delegate : public entropy_delegate_initializer {
	public:
		// NOLINTNEXTLINE(bugprone-crtp-constructor-accessibility)
		platform_entropy_delegate() : entropy_delegate_initializer{entropy_source} {}

	private:
		static auto entropy_source(unsigned char* buffer, std::size_t length) -> bool;
};

// Instrumentation and tracing
export class instrumentation_delegate : virtual public v8::Platform {
	public:
		auto GetTracingController() -> v8::TracingController* override;
		auto MonotonicallyIncreasingTime() -> double override;

		// There isn't really a great place to put this right now
		auto GetPageAllocator() -> v8::PageAllocator* override { return nullptr; }

	private:
		v8::TracingController tracing_controller_;
};

// ---

// `background_worker_delegate`
template <class Task>
auto background_worker_delegate<Task>::NumberOfWorkerThreads() -> int {
	return static_cast<int>(worker_runner_.thread_count());
}

template <class Task>
auto background_worker_delegate<Task>::CreateJobImpl(v8::TaskPriority priority, std::unique_ptr<v8::JobTask> job_task, const v8::SourceLocation& /*location*/) -> std::unique_ptr<v8::JobHandle> {
	return v8::platform::NewDefaultJobHandle(this, priority, std::move(job_task), NumberOfWorkerThreads());
}

template <class Task>
auto background_worker_delegate<Task>::PostTaskOnWorkerThreadImpl(v8::TaskPriority priority, std::unique_ptr<v8::Task> task, const v8::SourceLocation& /*location*/) -> void {
	worker_runner_.post(priority, std::move(task));
}

template <class Task>
auto background_worker_delegate<Task>::PostDelayedTaskOnWorkerThreadImpl(v8::TaskPriority /*priority*/, std::unique_ptr<v8::Task> task, double delay_in_seconds, const v8::SourceLocation& /*location*/) -> void {
	auto duration = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>{delay_in_seconds});
	worker_runner_.post_delayed(std::move(task), duration);
}

// `platform_handle`
template <class Delegate>
auto platform_handle::acquire(auto&&... args) -> platform_handle {
	auto make = [... args = std::forward<decltype(args)>(args) ] mutable -> std::shared_ptr<void> {
		return std::make_shared<Delegate>(std::forward<decltype(args)>(args)...);
	};
	return platform_handle{util::type_tag::of<Delegate>(), make};
}

template <class Delegate>
auto platform_entropy_delegate<Delegate>::entropy_source(unsigned char* buffer, std::size_t length) -> bool {
	if (auto* isolate = v8::Isolate::TryGetCurrent()) {
		if (Delegate::fill_random_bytes_for_isolate(isolate, buffer, length)) {
			return true;
		}
	}
	return fill_random_bytes(buffer, length);
}

} // namespace js::iv8::platform
