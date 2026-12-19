export module util:platform.thread;
import :functional.c_function_ref;
import :utility;
import std;

namespace util {

// Throws an `errno`-style result
auto check_system_error(int error) -> void {
	if (error != 0) {
		throw std::system_error{std::error_code{error, std::generic_category()}};
	}
}

// Subset of `std::thread` which accepts a stack size hint.
export class thread {
	public:
		using id = std::thread::id;
		using native_handle_type = std::thread::native_handle_type;

		struct stack_size_hint {
				constexpr explicit stack_size_hint(std::size_t size) noexcept : size{size} {}
				std::size_t size;
		};

		thread() = default;
		thread(const thread&) = delete;
		thread(thread&& other) noexcept;
		~thread();
		auto operator=(const thread&) -> thread& = delete;
		auto operator=(thread&& other) noexcept -> thread&;

		template <class Function>
		explicit thread(stack_size_hint hint, Function&& function);

		[[nodiscard]] auto get_id() const noexcept -> id;
		[[nodiscard]] auto joinable() const noexcept -> bool;
		[[nodiscard]] auto native_handle() -> native_handle_type;
		auto join() -> void;

	private:
#ifdef _WIN32
		std::thread thread_;
#else
		using entry_type = c_function_ref<auto(void*) noexcept -> void*>;
		auto start(stack_size_hint hint, entry_type entry) -> void;

		// nb: Value-initialized handle is "not a thread", same as libstdc++ & libc++
		native_handle_type handle_{};
#endif
};

// ---

#ifdef _WIN32
template <class Function>
thread::thread(stack_size_hint /*hint*/, Function&& function) :
		thread_{std::forward<Function>(function)} {}
#else
template <class Function>
thread::thread(stack_size_hint hint, Function&& function) {
	using function_type = std::decay_t<Function>;
	auto payload = std::make_unique<function_type>(std::forward<Function>(function));
	// Ownership of `payload` passes to the thread
	constexpr auto run = std::cw<[](function_type* payload) noexcept -> void* {
		(*std::unique_ptr<function_type>{payload})();
		return nullptr;
	}>;
	start(hint, entry_type{run, payload.get()});
	std::ignore = payload.release();
}
#endif

} // namespace util
