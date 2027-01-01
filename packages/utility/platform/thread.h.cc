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

// Subset of `std::thread` which accepts a stack size hint and a name hint.
export class thread {
	public:
		using id = std::thread::id;
		using native_handle_type = std::thread::native_handle_type;

		// Name shown in debuggers & profilers. A UTF-8 name longer than the platform supports is
		// truncated: 15 bytes on Linux, 63 bytes elsewhere.
		class name_hint {
			public:
#ifdef __linux__
				constexpr static auto max_size = 15UZ;
#else
				constexpr static auto max_size = 63UZ;
#endif

				constexpr explicit name_hint(std::string_view name) noexcept {
					auto size = std::min(name.size(), max_size);
					if (size < name.size()) {
						// Don't split a code point
						// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
						while (size > 0 && (static_cast<unsigned char>(name[ size ]) & 0xc0) == 0x80) {
							--size;
						}
					}
					std::ranges::copy(name.substr(0, size), name_.begin());
				}

				// NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
				explicit name_hint(std::u8string_view name) noexcept : name_hint{std::string_view{reinterpret_cast<const char*>(name.data()), name.size()}} {}

				[[nodiscard]] constexpr auto operator==(const name_hint&) const -> bool = default;
				[[nodiscard]] constexpr auto c_str() const noexcept -> const char* { return name_.data(); }

			private:
				std::array<char, max_size + 1> name_{};
		};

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
		explicit thread(stack_size_hint hint, name_hint name, Function&& function);

		[[nodiscard]] auto get_id() const noexcept -> id;
		[[nodiscard]] auto joinable() const noexcept -> bool;
		[[nodiscard]] auto native_handle() -> native_handle_type;
		auto join() -> void;

		// Rename the calling thread. It's a hint, failure is ignored.
		static auto set_current_name(const name_hint& name) noexcept -> void;

	private:
		template <class Function>
		explicit thread(stack_size_hint hint, Function&& function);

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

template <class Function>
thread::thread(stack_size_hint hint, name_hint name, Function&& function) :
		thread{
			hint,
			[ name, function = std::forward<Function>(function) ] mutable -> void {
				set_current_name(name);
				std::move(function)();
			},
		} {}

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
