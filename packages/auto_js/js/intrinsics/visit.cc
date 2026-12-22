export module auto_js:intrinsics.visit;
import :intrinsics.array_buffer;
import :intrinsics.bigint;
import :intrinsics.date;
import :intrinsics.error;
import :primitive.visit;
import :variant.visit;
import std;
import util;

namespace js {

// `bigint`
template <>
struct visit<void, bigint> : visit_value_tagged<bigint_tag_of<bigint>> {};

template <>
struct visit<void, std::int64_t> : visit_value_tagged<bigint_tag_of<std::int64_t>> {};

template <>
struct visit<void, std::uint64_t> : visit_value_tagged<bigint_tag_of<std::uint64_t>> {};

// `Date`
template <>
struct visit<void, js_clock::time_point> : visit_value_tagged<date_tag> {};

// `Error` types
template <>
struct visit<void, js::error_value> {
		template <class Accept>
		constexpr auto operator()(const js::error_value& subject, const Accept& accept) const -> accept_target_t<Accept> {
			return accept(error_tag{}, *this, subject);
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

template <>
struct visit<void, js::error> : visit<void, js::error_value> {
		template <class Accept>
		constexpr auto operator()(const js::error& subject, const Accept& accept) const -> accept_target_t<Accept> {
			return accept(error_tag{}, *this, js::error_value{subject});
		}
};

// `ArrayBuffer` & `SharedArrayBuffer` types
template <>
struct visit<void, array_buffer> : visit_value_tagged<array_buffer_tag> {};

template <>
struct visit<void, shared_array_buffer> : visit_value_tagged<shared_array_buffer_tag> {};

template <class Meta>
struct visit<Meta, data_block_variant> : visit<Meta, data_block_variant::value_type> {
		using visit<Meta, data_block_variant::value_type>::visit;
};

// `TypedArray` and `DataView` types
template <class Meta, class Tag>
struct visit_typed_array : visit<Meta, data_block_variant> {
	private:
		using visit_type = visit<Meta, data_block_variant>;

	public:
		using visit_type::visit_type;

		template <class Accept>
		constexpr auto operator()(auto&& subject, const Accept& accept) -> accept_target_t<Accept> {
			visit_type& visit_ = *this;
			return accept(Tag{}, visit_, std::forward<decltype(subject)>(subject));
		}
};

template <class Meta, class Type>
struct visit<Meta, typed_array<Type>> : visit_typed_array<Meta, typed_array_tag_of<Type>> {
		using visit_typed_array<Meta, typed_array_tag_of<Type>>::visit_typed_array;
};

template <class Meta>
struct visit<Meta, typed_array<void>> : visit_typed_array<Meta, data_view_tag> {
		using visit_typed_array<Meta, data_view_tag>::visit_typed_array;
};

// `util::any` holds a host object.
template <>
struct visit<void, util::any> : visit_value_tagged<host_object_tag> {};

} // namespace js
