export module v8_js:isolated.platform;
import :lock;
import :platform.delegate;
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

// Collect `platform` delegate classes
class isolated_platform final
		: virtual public v8::Platform,
			public isolated_agent_thread_cache,
			public platform::background_worker_delegate,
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
		virtual auto clock_time() -> std::int64_t = 0;
		virtual auto task_runner(v8::TaskPriority priority) -> std::shared_ptr<v8::TaskRunner> = 0;
		auto with_random_seed(std::optional<double> seed, const auto& callback);

		auto set_platform_isolate(v8::Isolate* isolate) -> void;
		static auto get_platform_isolate(v8::Isolate* isolate) -> isolated_platform_agent&;
		static auto try_platform_isolate(v8::Isolate* isolate) -> isolated_platform_agent*;
		static auto revive(isolate_lock_witness lock) -> isolated_platform_agent&;

	private:
		std::optional<double> random_seed_;
};

// Context lock from any agent which can make remote handles
export using platform_realm_scope = context_lock_witness_of<isolated_platform_agent, &isolated_platform_agent::revive, remote_handle_lock>;

// ---

auto isolated_platform_agent::with_random_seed(std::optional<double> seed, const auto& callback) {
	auto scope = util::scope_stack{random_seed_, seed};
	return callback();
}

} // namespace js::iv8::isolated
