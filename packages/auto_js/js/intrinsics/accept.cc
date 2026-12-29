module;
#include "auto_js/no_unique_address.h"
export module auto_js:intrinsics.accept;
import :intrinsics.array_buffer;
import :intrinsics.bigint;
import :intrinsics.date;
import :intrinsics.error;
import :intrinsics.external;
import :primitive.accept;
import :reference.accept;
import std;
import util;

namespace js {

// `bigint` types
template <>
struct accept<void, bigint> : accept_with_cast<bigint_tag_of, bigint, bigint> {};

template <>
struct accept<void, std::int64_t> : accept_with_cast<bigint_tag_of, bigint, std::int64_t> {};

template <>
struct accept<void, std::uint64_t> : accept_with_cast<bigint_tag_of, bigint, std::uint64_t> {};

// `Date`
template <>
struct accept<void, js_clock::time_point> : accept_without_narrowing<date_tag, js_clock::time_point> {};

// Value acceptor for a transferable type, which may also arrive claimed by a transfer list delegate
template <class Tag, class Type>
struct accept_transferable : accept_without_narrowing<Tag, Type> {
		using accept_without_narrowing<Tag, Type>::operator();

		template <class Subject>
		constexpr auto operator()(Tag /*tag*/, visit_holder /*visit*/, transferred_value<Subject, Type>&& subject) const -> Type {
			return *std::move(subject);
		}
};

// "Data block"
template <>
struct accept<void, data_block> : accept_without_narrowing<data_block_tag, data_block> {};

// `ArrayBuffer` & `SharedArrayBuffer` types
template <>
struct accept<void, array_buffer> : accept_transferable<array_buffer_tag, array_buffer> {};

template <>
struct accept<void, shared_array_buffer> : accept_without_narrowing<shared_array_buffer_tag, shared_array_buffer> {};

template <class Meta>
struct accept<Meta, data_block_variant> : accept<Meta, data_block_variant::value_type> {
	private:
		using accept_type = accept<Meta, data_block_variant::value_type>;

	public:
		explicit constexpr accept(auto* transfer) :
				accept_type{transfer},
				array_buffer_index_{accept_reference_of<Meta, array_buffer>::extract_type_index(transfer)},
				shared_array_buffer_index_{accept_reference_of<Meta, shared_array_buffer>::extract_type_index(transfer)} {}

		using accept_type::operator();

		// reference provider
		constexpr auto operator()(std::type_identity<data_block_variant> /*type*/, accepted_reference reference) const -> data_block_variant {
			if (reference.type_index() == array_buffer_index_) {
				return reference_of<array_buffer>{reference.id()};
			} else if (reference.type_index() == shared_array_buffer_index_) {
				return reference_of<shared_array_buffer>{reference.id()};
			} else {
				std::unreachable();
			}
		}

	private:
		unsigned array_buffer_index_;
		unsigned shared_array_buffer_index_;
};

// `ArrayBuffer` or `SharedArrayBuffer` bytes
struct accept_data_block_span {
		using accept_target_type = std::span<std::byte>;
		using tag_type = data_block_tag;

		constexpr auto operator()(data_block_tag /*tag*/, visit_holder /*visit*/, const auto& subject) const -> accept_target_type {
			return accept_target_type{subject};
		}
};

// `ArrayBuffer` bytes
struct accept_array_buffer_span {
		using accept_target_type = std::span<std::byte>;
		using tag_type = array_buffer_tag;

		constexpr auto operator()(array_buffer_tag /*tag*/, visit_holder /*visit*/, const auto& subject) const -> accept_target_type {
			return accept_target_type{subject};
		}

		consteval static auto accept_tags_of() { return std::tuple{array_buffer_tag{}}; }
};

// `TypedArray` and `DataView` types
template <class Meta, class Tag, class Type>
struct accept_typed_array {
	public:
		explicit constexpr accept_typed_array(auto* transfer) : accept_{transfer} {}

		constexpr auto operator()(Tag /*tag*/, auto& visit, auto&& subject) const -> Type {
			auto byte_offset = subject.byte_offset();
			auto size = subject.size();
			return Type{visit(std::forward<decltype(subject)>(subject).buffer(), accept_), byte_offset, size};
		}

		consteval static auto accept_tags_of() { return std::tuple{Tag{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }

	private:
		accept_value<Meta, data_block_variant> accept_;
};

template <class Meta, class Type>
struct accept<Meta, typed_array<Type>> : accept_typed_array<Meta, typed_array_tag_of<Type>, typed_array<Type>> {
		using accept_typed_array<Meta, typed_array_tag_of<Type>, typed_array<Type>>::accept_typed_array;
};

template <class Meta>
struct accept<Meta, typed_array<void>> : accept_typed_array<Meta, data_view_tag, typed_array<void>> {
		using accept_typed_array<Meta, data_view_tag, typed_array<void>>::accept_typed_array;
};

// Specialized against `Type`
template <class Meta, class Type, class AcceptBlock>
struct accept_typed_array_span;

// `std::span<Type>` / `js::local_span` - only accepts the matching `TypedArray`
template <class Meta, class Type, class AcceptBlock>
struct accept_typed_array_span {
		explicit constexpr accept_typed_array_span(auto* /*transfer*/) {}

		constexpr auto operator()(typed_array_tag_of<Type> /*tag*/, auto& visit, const auto& subject) const -> std::span<Type> {
			auto byte_span = visit(subject.buffer(), accept_data_block_);
			auto typed_span = std::span{reinterpret_cast<Type*>(byte_span.data() + subject.byte_offset()), byte_span.size() / sizeof(Type)};
			return typed_span.subspan(0, subject.size());
		}

		consteval static auto accept_tags_of() { return std::tuple{typed_array_tag_of<Type>{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }

	private:
		NO_UNIQUE_ADDRESS accept_value_with<Meta, AcceptBlock> accept_data_block_;
};

// `std::span<std::byte>` / `js::local_span` - accepts `Uint8Array` or a data block
template <class Meta, class AcceptBlock>
struct accept_typed_array_span<Meta, std::byte, AcceptBlock> {
	private:
		using data_block_tag_type = AcceptBlock::tag_type;

	public:
		explicit constexpr accept_typed_array_span(auto* /*transfer*/) {}

		constexpr auto operator()(data_block_tag_type tag, visit_holder visit, const auto& subject) const -> std::span<std::byte> {
			return accept_data_block_(tag, visit, subject);
		}

		constexpr auto operator()(typed_array_tag_of<std::uint8_t> /*tag*/, auto& visit, const auto& subject) const -> std::span<std::byte> {
			auto byte_span = visit(subject.buffer(), accept_data_block_);
			return byte_span.subspan(subject.byte_offset(), subject.size());
		}

		consteval static auto accept_tags_of() { return std::tuple<data_block_tag_type, typed_array_tag_of<std::uint8_t>>{}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }

	private:
		NO_UNIQUE_ADDRESS accept_value_with<Meta, AcceptBlock> accept_data_block_;
};

// `std::span<char>` / `js::local_span` - any data block from AcceptBlock, or any view on top of it.
// Used for loosey goosey WebIDL parameters
template <class Meta, class AcceptBlock>
struct accept_typed_array_span<Meta, char, AcceptBlock> {
	private:
		using data_block_tag_type = AcceptBlock::tag_type;

	public:
		explicit constexpr accept_typed_array_span(auto* /*transfer*/) {}

		constexpr auto operator()(data_block_tag_type tag, visit_holder visit, const auto& subject) const -> std::span<char> {
			return as_chars(accept_data_block_(tag, visit, subject));
		}

		template <std::convertible_to<array_buffer_view_tag> Tag>
		constexpr auto operator()(Tag tag, auto& visit, const auto& subject) const -> std::span<char> {
			constexpr auto element_size = util::overloaded{
				[]<class Type>(typed_array_tag_of<Type> /*tag*/) -> std::size_t { return sizeof(Type); },
				[](data_view_tag /*tag*/) -> std::size_t { return 1; },
			};
			auto byte_span = visit(subject.buffer(), accept_data_block_);
			return as_chars(byte_span.subspan(subject.byte_offset(), subject.size() * element_size(tag)));
		}

		consteval static auto accept_tags_of() { return std::tuple<data_block_tag_type, array_buffer_view_tag>{}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }

	private:
		static auto as_chars(std::span<std::byte> bytes) -> std::span<char> {
			return {reinterpret_cast<char*>(bytes.data()), bytes.size()};
		}

		NO_UNIQUE_ADDRESS accept_value_with<Meta, AcceptBlock> accept_data_block_;
};

// `js::shared_span` - accepts the matching `TypedArray`, and shares ownership of its data block.
template <class Meta, class Type>
struct accept<Meta, shared_span<Type>> {
	public:
		explicit constexpr accept(auto* /*transfer*/) {}

		constexpr auto operator()(typed_array_tag_of<Type> /*tag*/, auto& visit, const auto& subject) const -> shared_span<Type> {
			auto byte_offset = subject.byte_offset();
			auto byte_length = subject.size() * sizeof(Type);
			auto block = visit(subject.buffer(), accept_data_block_);
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
			auto* data = block.data() + byte_offset;
			return shared_span<Type>{
				data_block{byte_length, data_block::shared_pointer_type{std::move(block).acquire_ownership(), data}},
			};
		}

		consteval static auto accept_tags_of() { return std::tuple{typed_array_tag_of<Type>{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }

	private:
		NO_UNIQUE_ADDRESS accept_value<Meta, data_block> accept_data_block_;
};

// `std::span` - delegate to `accept_typed_array_span` w/ `accept_data_block_span`
template <class Meta, class Type>
struct accept<Meta, std::span<Type>> : accept_typed_array_span<Meta, std::remove_const_t<Type>, accept_data_block_span> {
		using accept_typed_array_span<Meta, std::remove_const_t<Type>, accept_data_block_span>::accept_typed_array_span;
};

// `js::local_span` - delegate to `accept_typed_array_span` w/ `accept_array_buffer_span` (no shared buffers)
template <class Meta, class Type>
struct accept<Meta, local_span<Type>> : accept_typed_array_span<Meta, std::remove_const_t<Type>, accept_array_buffer_span> {
		using accept_typed_array_span<Meta, std::remove_const_t<Type>, accept_array_buffer_span>::accept_typed_array_span;
};

// `tagged_external` acceptors
template <class Type>
struct accept<void, tagged_external<Type>> {
		constexpr auto operator()(object_tag /*tag*/, visit_holder /*visit*/, auto subject) const -> tagged_external<Type> {
			auto* pointer = subject.try_cast(type<Type>);
			if (pointer == nullptr) {
				throw js::type_error{u"Invalid object type"};
			} else {
				return tagged_external{*pointer};
			}
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

// `util::any` is a host object, claimed by a visitor delegate
template <>
struct accept<void, util::any> {
		template <class Subject>
		constexpr auto operator()(host_object_tag /*tag*/, visit_holder /*visit*/, transferred_value<Subject, util::any>&& subject) const -> util::any {
			return *std::move(subject);
		}

		// Re-transferred from a `referential_value`
		template <util::decays_to<util::any> Subject>
		constexpr auto operator()(host_object_tag /*tag*/, visit_holder /*visit*/, Subject&& subject) const -> auto&& {
			return std::forward<Subject>(subject);
		}

		constexpr static auto accept_tags_of() { return std::tuple{host_object_tag{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

} // namespace js
