export module util:platform.mmap;
import std;

namespace util {

// Read-only mmap of a whole file
export class mmap {
	public:
		mmap() = default;
		mmap(const mmap&) = delete;
		mmap(mmap&& other) noexcept : bytes_{std::exchange(other.bytes_, {})} {}
		~mmap();
		auto operator=(const mmap&) -> mmap& = delete;
		auto operator=(mmap&& other) noexcept -> mmap&;

		// Empty when the file is missing, empty, or cannot be mapped
		static auto map(const std::filesystem::path& path) -> mmap;

		explicit operator bool() const noexcept { return !bytes_.empty(); }
		[[nodiscard]] auto data() const noexcept -> const std::byte* { return bytes_.data(); }
		[[nodiscard]] auto size() const noexcept -> std::size_t { return bytes_.size(); }

	private:
		explicit mmap(std::span<const std::byte> bytes) noexcept : bytes_{bytes} {}

		std::span<const std::byte> bytes_;
};

} // namespace util
