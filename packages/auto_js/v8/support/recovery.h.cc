module;
#include <csetjmp>
export module v8_js:recovery;
import std;
import util;

namespace js::iv8 {

// Thrown from a `recovery_frame` after v8 reports a fatal error
export class fatal_error : public std::exception {
	public:
		fatal_error() = default;
		fatal_error(std::string location, std::string message) :
				location_{std::move(location)},
				message_{std::move(message)} {}

		[[nodiscard]] auto location() const noexcept -> const std::string& { return location_; }
		[[nodiscard]] auto message() const noexcept -> const std::string& { return message_; }
		[[nodiscard]] auto what() const noexcept -> const char* override { return message_.c_str(); }

	private:
		std::string location_;
		std::string message_;
};

// v8 fatal handler
export class recovery_frame : util::non_moveable {
	public:
		static auto fatal_callback(const char* location, const char* message) -> void;
		static auto invoke(std::invocable auto operation) -> decltype(auto);
		static auto stop(std::invocable auto operation) -> decltype(auto);

	private:
		recovery_frame();

		[[noreturn]] static auto throw_jump() -> void;
		static auto throw_set(fatal_error error) -> void;
		[[noreturn]] auto throw_rethrow() -> void;

		std::jmp_buf buffer_;
		fatal_error error_;
		util::scope_stack<recovery_frame*> scope_;
};

// ---

auto recovery_frame::invoke(std::invocable auto operation) -> decltype(auto) {
	auto frame = recovery_frame{};
	// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-array-to-pointer-decay, modernize-avoid-setjmp-longjmp)
	if (setjmp(frame.buffer_) == 0) {
		return operation();
	} else {
		frame.throw_rethrow();
	}
}

auto recovery_frame::stop(std::invocable auto operation) -> decltype(auto) {
	try {
		return operation();
	} catch (fatal_error& caught) {
		throw_set(std::move(caught));
	}
	throw_jump();
}

} // namespace js::iv8
