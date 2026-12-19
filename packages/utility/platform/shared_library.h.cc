export module util:platform.shared_library;
import std;

namespace util {

// Path of the shared library, or executable, which contains `address`
export auto shared_library_path(const void* address) -> std::optional<std::filesystem::path>;

} // namespace util
