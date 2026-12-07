module;
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif
module util;
import :platform.stack;
import std;

namespace util {

auto thread_stack_bounds::get() -> thread_stack_bounds {
#ifdef __APPLE__
	auto* thread = pthread_self();
	auto high = reinterpret_cast<std::uintptr_t>(pthread_get_stackaddr_np(thread));
	return {high - pthread_get_stacksize_np(thread), high};
#elifdef _WIN32
	ULONG_PTR low{};
	ULONG_PTR high{};
	GetCurrentThreadStackLimits(&low, &high);
	return {low, high};
#else
	pthread_attr_t attributes{};
	pthread_getattr_np(pthread_self(), &attributes);
	void* address{};
	std::size_t size{};
	pthread_attr_getstack(&attributes, &address, &size);
	pthread_attr_destroy(&attributes);
	auto low = reinterpret_cast<std::uintptr_t>(address);
	return {low, low + size};
#endif
}

} // namespace util
