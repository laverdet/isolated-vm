export module v8_js:transfer_allocator;
import std;
import util;
import v8;

namespace js::iv8 {

// Not really much of an allocator. It's an optional delegate which manages memory accounting for
// agents.
export class transfer_allocator {
	public:
		class scope;

		virtual ~transfer_allocator() = default;
		// Heap memory which is about to be allocated. Returns `false` if it would exceed the limit.
		[[nodiscard]] virtual auto reserve(v8::Isolate* isolate, std::size_t bytes) -> bool = 0;
		// Externally accounted memory
		[[nodiscard]] virtual auto acquire_external(v8::Isolate* isolate, std::size_t bytes) -> bool = 0;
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
