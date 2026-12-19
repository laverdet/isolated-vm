module;
#include <cassert>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elifdef __APPLE__
#include <mach/mach.h>
#include <pthread.h>
#else
#include <pthread.h>
#include <cerrno>
#include <ctime>
#endif
module util;
import :platform.cpu_clock;
import :platform.thread;
import std;

namespace util {
using duration = thread_cpu_clock::duration;
using time_point = thread_cpu_clock::time_point;

// `thread_cpu_clock`
#ifdef _WIN32

static_assert(std::same_as<thread_cpu_clock::native_handle_type, DWORD>);

auto duration_of(const FILETIME& time) -> duration {
	auto ticks = (std::uint64_t{time.dwHighDateTime} << 32) | std::uint64_t{time.dwLowDateTime};
	return duration{static_cast<duration::rep>(ticks)};
}

auto thread_time(HANDLE thread) -> time_point {
	// NOLINTNEXTLINE(cppcoreguidelines-init-variables)
	FILETIME creation;
	// NOLINTNEXTLINE(cppcoreguidelines-init-variables)
	FILETIME exit;
	// NOLINTNEXTLINE(cppcoreguidelines-init-variables)
	FILETIME kernel;
	// NOLINTNEXTLINE(cppcoreguidelines-init-variables)
	FILETIME user;
	if (GetThreadTimes(thread, &creation, &exit, &kernel, &user) == 0) {
		throw std::system_error{static_cast<int>(GetLastError()), std::system_category()};
	}
	return time_point{duration_of(kernel) + duration_of(user)};
}

auto thread_cpu_clock::this_thread() -> native_handle_type {
	return GetCurrentThreadId();
}

auto thread_cpu_clock::now() -> time_point {
	return thread_time(GetCurrentThread());
}

auto thread_cpu_clock::now(native_handle_type thread) -> time_point {
	auto* handle = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, thread);
	if (handle == nullptr) {
		throw std::system_error{static_cast<int>(GetLastError()), std::system_category()};
	}
	constexpr auto close_handle = [](HANDLE handle) -> void { CloseHandle(handle); };
	const auto close = std::unique_ptr<void, std::constant_wrapper<close_handle>>{handle};
	return thread_time(handle);
}

#elifdef __APPLE__

static_assert(std::same_as<thread_cpu_clock::native_handle_type, thread_act_t>);

auto thread_time(thread_act_t thread) -> time_point {
	thread_extended_info info;
	auto count = mach_msg_type_number_t{THREAD_EXTENDED_INFO_COUNT};
	if (thread_info(thread, THREAD_EXTENDED_INFO, reinterpret_cast<thread_info_t>(&info), &count) != KERN_SUCCESS) {
		throw std::system_error{std::make_error_code(std::errc::no_such_process)};
	}
	return time_point{duration{static_cast<duration::rep>(info.pth_user_time + info.pth_system_time)}};
}

auto thread_cpu_clock::this_thread() -> native_handle_type {
	// `mach_thread_self()` would also work, but it must be deallocated
	return pthread_mach_thread_np(pthread_self());
}

auto thread_cpu_clock::now() -> time_point {
	return thread_time(this_thread());
}

auto thread_cpu_clock::now(native_handle_type thread) -> time_point {
	return thread_time(thread);
}

#else

static_assert(std::same_as<thread_cpu_clock::native_handle_type, clockid_t>);

auto clock_time(clockid_t clock) -> time_point {
	// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
	timespec time;
	if (clock_gettime(clock, &time) != 0) {
		check_system_error(errno);
	}
	return time_point{std::chrono::seconds{time.tv_sec} + std::chrono::nanoseconds{time.tv_nsec}};
}

auto thread_cpu_clock::this_thread() -> native_handle_type {
	// NOLINTNEXTLINE(cppcoreguidelines-init-variables)
	clockid_t clock;
	check_system_error(pthread_getcpuclockid(pthread_self(), &clock));
	return clock;
}

auto thread_cpu_clock::now() -> time_point {
	return clock_time(CLOCK_THREAD_CPUTIME_ID);
}

auto thread_cpu_clock::now(native_handle_type thread) -> time_point {
	return clock_time(thread);
}

#endif

// `cpu_time_accumulator::scope`
cpu_time_accumulator::scope::scope(cpu_time_accumulator& meter) :
		meter_{&meter},
		thread_{thread_cpu_clock::this_thread()},
		start_{thread_cpu_clock::now()} {
	auto lock = meter_->storage_.write();
	assert(std::ranges::none_of(lock->running, [ & ](const scope& running) { return running.thread_ == thread_; }));
	lock->running.push_back(*this);
}

cpu_time_accumulator::scope::~scope() {
	if (meter_ != nullptr) {
		auto lock = meter_->storage_.write();
		lock->running.erase(running_list_type::s_iterator_to(*this));
		lock->elapsed += thread_cpu_clock::now() - start_;
	}
}

// `cpu_time_accumulator`
auto cpu_time_accumulator::elapsed() const -> duration {
	auto lock = storage_.read();
	auto elapsed = lock->elapsed;
	for (const auto& running : lock->running) {
		elapsed += thread_cpu_clock::now(running.thread_) - running.start_;
	}
	return elapsed;
}

} // namespace util
