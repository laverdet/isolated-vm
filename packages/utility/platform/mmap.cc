module;
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
module util;
import :platform.mmap;
import std;

namespace util {

mmap::~mmap() {
	if (!bytes_.empty()) {
#ifdef _WIN32
		UnmapViewOfFile(bytes_.data());
#else
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
		munmap(const_cast<std::byte*>(bytes_.data()), bytes_.size());
#endif
	}
}

// NOLINTNEXTLINE(bugprone-unhandled-self-assignment)
auto mmap::operator=(mmap&& other) noexcept -> mmap& {
	// The previous mapping is released when `other` is destroyed
	std::swap(bytes_, other.bytes_);
	return *this;
}

auto mmap::map(const std::filesystem::path& path) -> mmap {
#ifdef _WIN32
	constexpr auto close_handle_ = [](const HANDLE* handle) -> void { CloseHandle(*handle); };
	using handle_guard = std::unique_ptr<const HANDLE, std::constant_wrapper<close_handle_>>;
	const auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return {};
	}
	const auto close_file = handle_guard{&file};
	LARGE_INTEGER size{};
	if (GetFileSizeEx(file, &size) == 0) {
		return {};
	}
	const auto mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
	if (mapping == nullptr) {
		return {};
	}
	// The view keeps the mapping alive
	const auto close_mapping = handle_guard{&mapping};
	const auto* data = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
	if (data == nullptr) {
		return {};
	}
	return mmap{{static_cast<const std::byte*>(data), static_cast<std::size_t>(size.QuadPart)}};
#else
	// NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
	const auto fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
	if (fd == -1) {
		return {};
	}
	constexpr auto close_fd_ = [](const int* fd) -> void { close(*fd); };
	const auto close_fd = std::unique_ptr<const int, std::constant_wrapper<close_fd_>>{&fd};
	struct stat status{};
	if (fstat(fd, &status) != 0) {
		return {};
	}
	const auto size = static_cast<std::size_t>(status.st_size);
	const void* data = ::mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
	if (data == MAP_FAILED) {
		return {};
	}
	return mmap{{static_cast<const std::byte*>(data), size}};
#endif
}

} // namespace util
