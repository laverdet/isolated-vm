module;
#include <cassert>
module v8_js;
import :isolated.agent;
import :isolated.platform;
import std;

namespace js::iv8::isolated {

// isolated_platform
auto isolated_platform::acquire(unsigned concurrency) -> platform::platform_handle {
	return platform::platform_handle::acquire<isolated_platform>(concurrency);
}

auto isolated_platform::GetForegroundTaskRunner(v8::Isolate* isolate, v8::TaskPriority priority) -> std::shared_ptr<v8::TaskRunner> {
	return isolated_platform_agent::get_platform_isolate(isolate).task_runner(priority);
}

auto isolated_platform::CurrentClockTimeMilliseconds() -> std::int64_t {
	return isolated_platform_agent::get_platform_isolate(v8::Isolate::GetCurrent()).clock_time();
}

auto isolated_platform::CurrentClockTimeMillis() -> double {
	return static_cast<double>(CurrentClockTimeMilliseconds());
}

auto isolated_platform::fill_random_bytes_for_isolate(v8::Isolate* isolate, unsigned char* buffer, std::size_t length) -> bool {
	if (length == sizeof(std::int64_t)) {
		// v8 uses the same entropy source for `Math.random()` and also memory page randomization. We
		// want to control the `Math.random()` seed without giving up memory randomness. Anyway it seems
		// like the generator is initialized lazily, once per isolate, on context creation. So we just
		// control the randomness in that one case.
		auto& host = isolated_platform_agent::get_platform_isolate(isolate);
		auto seed = std::exchange(host.random_seed_, std::nullopt);
		if (seed) {
			std::memcpy(buffer, &seed.value(), sizeof(std::int64_t));
			return true;
		}
	}
	return fill_random_bytes(buffer, length);
}

// isolated_platform_agent
auto isolated_platform_agent::set_platform_isolate(v8::Isolate* isolate) -> void {
	agent_data_slot.set(isolate, this);
}

auto isolated_platform_agent::get_platform_isolate(v8::Isolate* isolate) -> isolated_platform_agent& {
	auto* agent = try_platform_isolate(isolate);
	assert(agent != nullptr);
	return *agent;
}

auto isolated_platform_agent::try_platform_isolate(v8::Isolate* isolate) -> isolated_platform_agent* {
	return static_cast<isolated_platform_agent*>(agent_data_slot.get(isolate));
}

auto isolated_platform_agent::revive(isolate_lock_witness lock) -> isolated_platform_agent& {
	return get_platform_isolate(lock.isolate());
}

} // namespace js::iv8::isolated
