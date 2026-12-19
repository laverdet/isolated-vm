module;
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
module util;
import :platform.shared_library;
import std;

namespace util {

auto shared_library_path(const void* address) -> std::optional<std::filesystem::path> {
#ifdef _WIN32
	HMODULE module;
	constexpr auto flags = DWORD{GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT};
	if (GetModuleHandleExW(flags, static_cast<LPCWSTR>(address), &module) == 0) {
		return std::nullopt;
	}
	// 64kb + '\0'
	constexpr auto max_length = std::numeric_limits<USHORT>::max() / sizeof(WCHAR) + 1;
	auto buffer = std::wstring{};
	buffer.resize_and_overwrite(max_length, [ & ](wchar_t* data, std::size_t size) -> std::size_t {
		return GetModuleFileNameW(module, data, static_cast<DWORD>(size));
	});
	if (buffer.empty()) {
		return std::nullopt;
	}
	buffer.shrink_to_fit();
	return std::filesystem::path{std::move(buffer)};
#else
	Dl_info info;
	if (dladdr(address, &info) == 0 || info.dli_fname == nullptr) {
		return std::nullopt;
	}
	return std::filesystem::path{info.dli_fname};
#endif
}

} // namespace util
