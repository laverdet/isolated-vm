module;
#include <cassert>
module v8_js;
import std;

namespace js::iv8::isolated {

auto cluster::acquire_agent_storage() -> std::shared_ptr<agent_storage> {
	auto storage = std::make_shared<agent_storage>(*this);
	agent_storage_.write()->push_back(*storage);
	return storage;
}

// NOLINTNEXTLINE(performance-unnecessary-value-param)
auto cluster::release_agent_storage(std::shared_ptr<agent_storage> storage) -> void {
	agent_storage_.write()->erase(agent_storage_list_type::s_iterator_to(*storage));
	if (storage->foreground_runner().scheduler().is_this_thread()) {
		destroy_(std::any{std::move(storage)});
	}
}

auto cluster::retain_for_fatal() -> void {
	std::ignore = util::release_shared_ptr_control_block(platform_.shared());
}

} // namespace js::iv8::isolated
