export module util:platform.cpu_clock;
import :platform.lockable;
import :utility;
import boost;
import std;

namespace util {

// Measures active CPU time consumed by a thread
export class thread_cpu_clock {
	public:
#ifdef _WIN32
		// `FILETIME` ticks
		using period = std::ratio<1, 10'000'000>;
		// Thread id, since the current thread's `HANDLE` is a pseudo-handle
		using native_handle_type = unsigned long;
#elifdef __APPLE__
		using period = std::nano;
		// `thread_act_t`
		using native_handle_type = unsigned int;
#else
		using period = std::nano;
		// `clockid_t` of the thread's CPU clock
		using native_handle_type = int;
#endif
		using rep = std::int64_t;
		using duration = std::chrono::duration<rep, period>;
		using time_point = std::chrono::time_point<thread_cpu_clock>;
		constexpr static auto is_steady = true;

		[[nodiscard]] static auto now() -> time_point;
		[[nodiscard]] static auto now(native_handle_type thread) -> time_point;
		[[nodiscard]] static auto this_thread() -> native_handle_type;
};

// Accumulates the CPU time of the threads which enter its scopes. The total can be read from any
// thread at any time, including the time of scopes which are still running.
export class cpu_time_accumulator : non_moveable {
	public:
		using duration = thread_cpu_clock::duration;

		// Meters the current thread for the duration of the scope. A thread must not enter the same
		// accumulator twice at once. A default-constructed scope meters nothing.
		class scope : non_moveable {
			public:
				scope() = default;
				explicit scope(cpu_time_accumulator& meter);
				~scope();

			private:
				friend cpu_time_accumulator;
				using intrusive_safe_mode = boost::intrusive::link_mode<boost::intrusive::safe_link>;
				using intrusive_list_hook = boost::intrusive::list_member_hook<intrusive_safe_mode>;

				intrusive_list_hook list_hook_;
				cpu_time_accumulator* meter_ = nullptr;
				thread_cpu_clock::native_handle_type thread_;
				thread_cpu_clock::time_point start_;

			public:
				using intrusive_hook = boost::intrusive::member_hook<scope, intrusive_list_hook, &scope::list_hook_>;
		};

		// Time of finished scopes, plus the time of running scopes so far
		[[nodiscard]] auto elapsed() const -> duration;

	private:
		using intrusive_no_size = boost::intrusive::constant_time_size<false>;
		using running_list_type = boost::intrusive::list<scope, intrusive_no_size, scope::intrusive_hook>;

		struct storage {
				duration elapsed{};
				running_list_type running;
		};

		lockable<storage, std::shared_mutex> storage_;
};

} // namespace util
