export module v8_js:transfer_allocator;
import std;
import util;
import v8;

namespace js::iv8 {

// There's no great place to put this constant..
// Throw from entry visitor if less than 64kb of stack space remains
// Also, this won't provide protection for nodejs addons compiling in v8 mode, but that's not used
// directly in this project
constexpr auto transfer_stack_floor = std::cw<std::size_t{64} << 10>;

// Not really much of an allocator. It's an optional delegate which manages memory accounting for
// agents.
export class transfer_allocator {
	public:
		class scope;

		virtual ~transfer_allocator() = default;
		// Externally accounted memory
		[[nodiscard]] virtual auto acquire_external(std::size_t bytes) -> bool = 0;
		// Heap memory which is about to be allocated. Returns `false` if it would exceed the limit.
		[[nodiscard]] virtual auto reserve(std::size_t bytes) -> bool = 0;
		virtual auto release_external(std::size_t bytes) -> void = 0;

		static auto current() -> const std::shared_ptr<transfer_allocator>&;
};

// Installs `allocator` on this thread for the duration of the scope
class transfer_allocator::scope : util::non_moveable {
	public:
		explicit scope(const std::shared_ptr<transfer_allocator>& allocator);

	private:
		util::scope_stack<const std::shared_ptr<transfer_allocator>*> scope_;
};

} // namespace js::iv8
