module;
#include <cassert>
module v8_js;
import std;

namespace js::iv8::isolated {

cluster::~cluster() {
	// Sever active agents
	auto hosts = [ & ] -> auto {
		auto lock = registry_.write();
		lock->collect.reset();
		auto hosts = std::vector<std::shared_ptr<agent_host>>{};
		hosts.reserve(lock->agents.size());
		for (auto& storage : lock->agents) {
			if (auto host = storage.host_.lock()) {
				hosts.push_back(std::move(host));
			}
		}
		return hosts;
	}();
	for (const auto& host : hosts) {
		host->sever();
	}
	hosts.clear();
	// Drain agents
	auto lock = registry_.write_waitable([](const registry& registry) -> bool {
		return registry.agents.empty();
	});
	lock.wait();
}

auto cluster::acquire_agent_storage(const util::thread::name_hint& thread_name) -> std::shared_ptr<agent_storage> {
	auto storage = std::make_shared<agent_storage>(*this, thread_name);
	registry_.write()->agents.push_back(*storage);
	return storage;
}

auto cluster::attach_host(agent_storage& storage, const std::shared_ptr<agent_host>& host) -> void {
	auto lock = registry_.write();
	if (lock->collect) {
		storage.host_ = host;
	} else {
		host->sever();
	}
}

auto cluster::collect() -> void {
	auto orphans = std::exchange(registry_.write()->orphans, {});
}

// NOLINTNEXTLINE(performance-unnecessary-value-param)
auto cluster::release_agent_storage(std::shared_ptr<agent_storage> storage) -> void {
	auto lock = registry_.write_notify();
	lock->agents.erase(agent_storage_list_type::s_iterator_to(*storage));
	if (storage->foreground_runner().scheduler().is_this_thread()) {
		lock->orphans.push_back(std::move(storage));
		if (lock->collect) {
			(*lock->collect)();
		}
	}
}

auto cluster::retain_for_fatal(agent_storage& storage) -> void {
	// The platform is never released, since the agent's threads may be stuck in it
	std::ignore = util::release_shared_ptr_control_block(platform_.shared());
	// The agent is never destroyed either, so the destructor doesn't wait for it
	registry_.write_notify()->agents.erase(agent_storage_list_type::s_iterator_to(storage));
}

} // namespace js::iv8::isolated
