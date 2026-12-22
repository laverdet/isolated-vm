module;
#ifdef _WIN32
#include <intrin.h>
#include <windows.h>
#else
#include <pthread.h>
#endif
module util;
import :platform.stack;
import std;

namespace util {

auto get_() -> thread_stack_bounds {
#ifdef __APPLE__
	auto* thread = pthread_self();
	auto high = reinterpret_cast<std::uintptr_t>(pthread_get_stackaddr_np(thread));
	return {.low = high - pthread_get_stacksize_np(thread), .high = high};
#elifdef _WIN32
	ULONG_PTR low{};
	ULONG_PTR high{};
	GetCurrentThreadStackLimits(&low, &high);
	return {.low = low, .high = high};
#else
	pthread_attr_t attributes{};
	pthread_getattr_np(pthread_self(), &attributes);
	void* address{};
	std::size_t size{};
	pthread_attr_getstack(&attributes, &address, &size);
	pthread_attr_destroy(&attributes);
	auto low = reinterpret_cast<std::uintptr_t>(address);
	return {.low = low, .high = low + size};
#endif
}

auto thread_stack_bounds::get() -> thread_stack_bounds {
	thread_local const auto bounds = get_();
	return bounds;
}

// asan-compatible stack discovery
auto current_stack_position() -> std::uintptr_t {
#if defined(_MSC_VER) && !defined(__clang__)
	return reinterpret_cast<std::uintptr_t>(_AddressOfReturnAddress());
#else
	return reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0));
#endif
}

auto thread_stack_bounds::remaining() const -> std::size_t {
	auto current = current_stack_position();
	return low > current ? 0 : current - low;
}

auto thread_stack_bounds::used() const -> std::size_t {
	auto current = current_stack_position();
	return high > current ? high - current : 0;
}

} // namespace util
