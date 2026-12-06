module v8_js;
import :transfer_allocator;
import std;
import util;

namespace js::iv8 {

thread_local const std::shared_ptr<transfer_allocator>* current_transfer_allocator = nullptr;

auto transfer_allocator::current() -> const std::shared_ptr<transfer_allocator>& {
	constexpr auto get_none = []() -> auto& {
		const static std::shared_ptr<transfer_allocator> none{};
		return none;
	};
	return current_transfer_allocator == nullptr ? get_none() : *current_transfer_allocator;
}

transfer_allocator::scope::scope(const std::shared_ptr<transfer_allocator>& allocator) :
		scope_{current_transfer_allocator, &allocator} {}

} // namespace js::iv8
