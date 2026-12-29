export module auto_js:intrinsics.array_buffer;
import :reference_of;
import std;

namespace js {

// "Data block" [6.2.9]. v8 calls it `BackingStore`.
export class data_block {
	public:
		// NOLINTNEXTLINE(modernize-avoid-c-arrays)
		using array_type = std::byte[];
		using shared_pointer_type = std::shared_ptr<array_type>;
		constexpr static auto max_align_v = 8;

		data_block() = default;

		// copy from view
		explicit constexpr data_block(std::span<const std::byte> data) :
				data_block{data.size(), {new (std::align_val_t{max_align_v}) std::byte[ data.size() ], delete_as_array}} {
			std::ranges::copy(data, this->data());
		}

		// acquire memory block
		constexpr data_block(std::size_t byte_length, shared_pointer_type data) :
				byte_length_{byte_length},
				data_{std::move(data)} {}

		// getters
		[[nodiscard]] constexpr auto byte_length() const -> std::size_t { return byte_length_; }
		[[nodiscard]] constexpr auto data() const -> const std::byte* { return data_.get(); }
		[[nodiscard]] constexpr auto data() -> std::byte* { return data_.get(); }
		explicit constexpr operator std::span<std::byte>() { return {data(), byte_length()}; }
		explicit constexpr operator std::span<const std::byte>() const { return {data(), byte_length()}; }

		// take ownership of this data block, leaving a moved-from value
		constexpr auto acquire_ownership() && -> shared_pointer_type { return std::move(data_); }

	private:
		static auto delete_as_array(std::byte* data) -> void {
			operator delete[](data, std::align_val_t{max_align_v});
		}

		std::size_t byte_length_ = 0;
		shared_pointer_type data_;
};

// Explicit tag to share an underlying `data_block` in an `array_buffer`
export struct share_block_t {
		explicit share_block_t() = default;
};
export constexpr auto share_block = share_block_t{};

// `ArrayBuffer`
export class array_buffer : public data_block {
	public:
		array_buffer() = default;
		~array_buffer() = default;

		// copy from view
		explicit constexpr array_buffer(std::span<const std::byte> data) : data_block{data} {}

		// copyable
		constexpr array_buffer(const array_buffer& right) : array_buffer{std::span<const std::byte>{right}} {}
		explicit constexpr array_buffer(const data_block& block) : data_block{std::span<const std::byte>{block}} {}

		auto operator=(const array_buffer& right) -> array_buffer& {
			if (this != &right) {
				*this = array_buffer{right};
			}
			return *this;
		}

		// moveable
		array_buffer(array_buffer&& right) = default;
		explicit constexpr array_buffer(data_block&& block) : data_block{std::move(block)} {}
		auto operator=(array_buffer&& right) -> array_buffer& = default;

		// shareable
		constexpr array_buffer(share_block_t /*share*/, const data_block& block) : data_block{block} {}
		constexpr array_buffer(share_block_t /*share*/, data_block&& block) : data_block{std::move(block)} {}
		constexpr array_buffer(share_block_t /*share*/, std::size_t byte_length, shared_pointer_type data) :
				data_block{byte_length, std::move(data)} {}
};

// `SharedArrayBuffer`
export class shared_array_buffer : public data_block {
	public:
		using data_block::data_block;
		shared_array_buffer() = default;

		// from existing data block
		explicit constexpr shared_array_buffer(const data_block& block) : data_block{block} {}
		explicit constexpr shared_array_buffer(data_block&& block) : data_block{std::move(block)} {}
};

// Any data block type
export struct data_block_variant : public std::variant<reference_of<array_buffer>, reference_of<shared_array_buffer>> {
	public:
		using value_type = std::variant<reference_of<array_buffer>, reference_of<shared_array_buffer>>;
		using value_type::value_type;

		// NOLINTNEXTLINE(google-explicit-constructor)
		constexpr data_block_variant(value_type value) : value_type{value} {}
};

// `Uint8Array`, `Int16Array`, etc.
// nb: Type:void is `DataView`
export template <class Type>
class typed_array {
	public:
		typed_array() = default;

		// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
		typed_array(data_block_variant buffer, std::size_t byte_offset, std::size_t length) :
				data_{buffer},
				byte_offset_{byte_offset},
				length_{length} {}

		[[nodiscard]] constexpr auto buffer() && -> data_block_variant { return data_; }
		[[nodiscard]] constexpr auto byte_offset() const -> std::size_t { return byte_offset_; }
		[[nodiscard]] constexpr auto size() const -> std::size_t { return length_; }

	private:
		data_block_variant data_;
		std::size_t byte_offset_{};
		std::size_t length_{};
};

// `std::span` which will not accept a `SharedArrayBuffer`
export template <class Type>
struct local_span : std::span<Type> {
		using std::span<Type>::span;
};

template <class It, class EndOrSize>
local_span(It, EndOrSize) -> local_span<std::remove_reference_t<std::iter_reference_t<It>>>;

template <class Range>
local_span(Range&&) -> local_span<std::remove_reference_t<std::ranges::range_reference_t<Range>>>;

// `std::span` which implicitly shares ownership of an `ArrayBuffer` or `SharedArrayBuffer`
export template <class Type>
class shared_span {
	public:
		shared_span() = default;
		explicit constexpr shared_span(data_block block) : block_{std::move(block)} {}

		[[nodiscard]] constexpr auto block() const& -> const data_block& { return block_; }
		[[nodiscard]] constexpr auto block() && -> data_block { return std::move(block_); }

		explicit operator std::span<Type>() { return {reinterpret_cast<Type*>(block_.data()), size()}; }
		explicit operator std::span<const Type>() const { return {reinterpret_cast<const Type*>(block_.data()), size()}; }

	private:
		[[nodiscard]] constexpr auto size() const -> std::size_t { return block_.byte_length() / sizeof(Type); }

		data_block block_;
};

} // namespace js
