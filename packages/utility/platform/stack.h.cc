export module util:platform.stack;
import std;

namespace util {

export struct thread_stack_bounds {
		static auto get() -> thread_stack_bounds;

		std::uintptr_t low;
		std::uintptr_t high;
};

} // namespace util
