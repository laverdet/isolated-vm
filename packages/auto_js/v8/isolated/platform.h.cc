export module v8_js:isolated.platform;
import :embedder_data_slot;
import :lock;
import :platform.delegate;
import :platform.task;
import :platform.thread_cache;
import :remote;
import std;
import util;
import v8;

namespace js::iv8::isolated {

// `platform::background_worker_delegate` is a base class and requires a thread cache, so this is
// another base class which initializes first
class isolated_agent_thread_cache {
	public:
		explicit isolated_agent_thread_cache(unsigned concurrency) :
				thread_cache_{concurrency} {}
		auto foreground_thread_cache() -> platform::thread_cache& { return thread_cache_; }

	protected:
		auto worker_thread_cache() -> platform::thread_cache& { return thread_cache_; }

	private:
		platform::thread_cache thread_cache_;
};

// Work task with background time attribution
class attributed_task : public platform::invocable_task {
	public:
		explicit attributed_task(platform::task_type task);
		auto operator()(util::inplace_stop_token stop_token) -> void;

	private:
		std::shared_ptr<util::cpu_time_accumulator> meter_;
};

// Collect `platform` delegate classes
class isolated_platform final
		: virtual public v8::Platform,
			public isolated_agent_thread_cache,
			public platform::background_worker_delegate<attributed_task>,
			public platform::instrumentation_delegate,
			public platform::platform_entropy_delegate<isolated_platform>,
			public platform::initialization_delegate {
	public:
		explicit isolated_platform(unsigned concurrency) :
				isolated_agent_thread_cache{concurrency},
				background_worker_delegate{worker_thread_cache()},
				initialization_delegate{this} {}

		auto CurrentClockTimeMilliseconds() -> std::int64_t override;
		auto CurrentClockTimeMillis() -> double override;
		auto GetForegroundTaskRunner(v8::Isolate* isolate, v8::TaskPriority priority) -> std::shared_ptr<v8::TaskRunner> override;

		static auto acquire(unsigned concurrency) -> platform::platform_handle;
		static auto fill_random_bytes_for_isolate(v8::Isolate* isolate, unsigned char* buffer, std::size_t length) -> bool;
};

export class isolated_platform_agent {
	public:
		friend isolated_platform;
		virtual ~isolated_platform_agent() = default;
		// Meter which worker tasks posted on behalf of this agent charge their time to
		virtual auto background_cpu_time() -> std::shared_ptr<util::cpu_time_accumulator> = 0;
		virtual auto clock_time() -> std::int64_t = 0;
		virtual auto task_runner(v8::TaskPriority priority) -> std::shared_ptr<v8::TaskRunner> = 0;
		auto with_random_seed(std::optional<double> seed, const auto& callback);

		template <class Type>
		auto as() -> Type*;

		auto set_platform_isolate(v8::Isolate* isolate) -> void;
		static auto get_platform_isolate(v8::Isolate* isolate) -> isolated_platform_agent&;
		static auto try_platform_isolate(v8::Isolate* isolate) -> isolated_platform_agent*;
		static auto revive(isolate_lock_witness lock) -> isolated_platform_agent&;

	protected:
		explicit isolated_platform_agent(util::type_tag type) : type_{type} {}

	private:
		constexpr static auto agent_data_slot = isolate_embedder_data_slot<isolated_platform_agent>{0};
		util::type_tag type_;
		std::optional<double> random_seed_;
};

// Generic platform agent locks
export using platform_isolate_lock = isolate_lock_witness_of<isolated_platform_agent, &isolated_platform_agent::revive>;
export using platform_realm_scope = context_lock_witness_of<isolated_platform_agent, &isolated_platform_agent::revive, remote_handle_lock>;

// ---

template <class Type>
auto isolated_platform_agent::as() -> Type* {
	if (type_ == util::type_tag::of<Type>()) {
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
		return static_cast<Type*>(this);
	} else {
		return nullptr;
	}
}

auto isolated_platform_agent::with_random_seed(std::optional<double> seed, const auto& callback) {
	auto scope = util::scope_stack{random_seed_, seed};
	return callback();
}

} // namespace js::iv8::isolated
