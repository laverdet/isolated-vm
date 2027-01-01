module;
#ifdef _WIN32
#include <windows.h>
#else
#include <limits.h>
#include <pthread.h>
#include <unistd.h>
#endif
module util;
import :platform.thread;
import std;

namespace util {

#ifdef _WIN32

thread::thread(thread&& other) noexcept = default;
thread::~thread() = default;
auto thread::operator=(thread&& other) noexcept -> thread& = default;
auto thread::get_id() const noexcept -> id {
	return thread_.get_id();
}
auto thread::joinable() const noexcept -> bool {
	return thread_.joinable();
}
auto thread::native_handle() -> native_handle_type {
	return thread_.native_handle();
}
auto thread::join() -> void {
	thread_.join();
}

#else

// libstdc++ & libc++ both implement `std::thread::id` as a plain `pthread_t`
static_assert(std::same_as<thread::native_handle_type, pthread_t>);
static_assert(sizeof(thread::id) == sizeof(pthread_t));

auto stack_size_for(thread::stack_size_hint hint) -> std::size_t {
	// macOS rejects sizes which are not a multiple of the page size
	const auto page_size = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
	const auto size = std::max(hint.size, static_cast<std::size_t>(PTHREAD_STACK_MIN));
	return (size + page_size - 1) / page_size * page_size;
}

auto thread::start(stack_size_hint hint, entry_type entry) -> void {
	pthread_attr_t attributes{};
	check_system_error(pthread_attr_init(&attributes));
	constexpr auto destroy_attributes_ = [](pthread_attr_t* attr) -> void { pthread_attr_destroy(attr); };
	const auto destroy_attributes = std::unique_ptr<pthread_attr_t, std::constant_wrapper<destroy_attributes_>>{&attributes};
	// nb: It's a hint, failure is fine
	pthread_attr_setstacksize(&attributes, stack_size_for(hint));
	check_system_error(pthread_create(&handle_, &attributes, entry.function(), entry.data()));
}

thread::thread(thread&& other) noexcept : handle_{std::exchange(other.handle_, {})} {}

thread::~thread() {
	if (joinable()) {
		std::terminate();
	}
}

auto thread::operator=(thread&& other) noexcept -> thread& {
	if (joinable()) {
		std::terminate();
	}
	handle_ = std::exchange(other.handle_, {});
	return *this;
}

auto thread::get_id() const noexcept -> id {
	return std::bit_cast<id>(handle_);
}

auto thread::joinable() const noexcept -> bool {
	return get_id() != id{};
}

// NOLINTNEXTLINE(readability-make-member-function-const)
auto thread::native_handle() -> native_handle_type {
	return handle_;
}

auto thread::join() -> void {
	if (!joinable()) {
		throw std::system_error{std::make_error_code(std::errc::invalid_argument)};
	}
	if (pthread_equal(handle_, pthread_self()) != 0) {
		throw std::system_error{std::make_error_code(std::errc::resource_deadlock_would_occur)};
	}
	check_system_error(pthread_join(handle_, nullptr));
	handle_ = {};
}

#endif

auto thread::set_current_name(const name_hint& name) noexcept -> void {
#if defined(_WIN32)
	// nb: UTF-16 never needs more code units than UTF-8
	auto wide = std::array<wchar_t, name_hint::max_size + 1>{};
	if (MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, wide.data(), static_cast<int>(wide.size())) != 0) {
		SetThreadDescription(GetCurrentThread(), wide.data());
	}
#elif defined(__APPLE__)
	pthread_setname_np(name.c_str());
#else
	pthread_setname_np(pthread_self(), name.c_str());
#endif
}

} // namespace util
