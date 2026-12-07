export module util:platform.stack;
import std;

namespace util {

export struct thread_stack_bounds {
		[[nodiscard]] auto remaining() const -> std::size_t;
		[[nodiscard]] auto used() const -> std::size_t;
		static auto get() -> thread_stack_bounds;

		std::uintptr_t low;
		std::uintptr_t high;
};

} // namespace util
