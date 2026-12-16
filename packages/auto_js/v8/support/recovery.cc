module;
#include <csetjmp>
#include <cstdio>
module v8_js;
import std;

namespace js::iv8 {

thread_local recovery_frame* current = nullptr;

[[noreturn]] auto abort_with_fatal_error(const char* location, const char* message) -> void {
	// NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg, modernize-use-std-print)
	std::fprintf(stderr, "\n#\n# Fatal error in %s\n# %s\n#\n\n", location, message);
	std::fflush(stderr);
	std::abort();
}

// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
recovery_frame::recovery_frame() :
		scope_{current, this} {}

auto recovery_frame::fatal_callback(const char* location, const char* message) -> void {
	if (current == nullptr || std::uncaught_exceptions() > 0) {
		abort_with_fatal_error(location, message);
	} else {
		throw_set(fatal_error{location, message});
		throw_jump();
	}
}

auto recovery_frame::throw_set(fatal_error error) -> void {
	auto* frame = current;
	if (frame == nullptr) {
		abort_with_fatal_error(error.location().c_str(), error.message().c_str());
	} else {
		frame->error_ = std::move(error);
	}
}

auto recovery_frame::throw_jump() -> void {
	// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-array-to-pointer-decay, modernize-avoid-setjmp-longjmp)
	std::longjmp(current->buffer_, 1);
}

auto recovery_frame::throw_rethrow() -> void {
	throw std::move(error_);
}

} // namespace js::iv8
