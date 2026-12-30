export module v8_js:handle.value;
import :value.tag;
import auto_js;
import std;
import v8;

namespace js::iv8 {

template <class Tag>
struct value_specialization;

// nb: This corresponds to `js::napi::value_of<T>`. `v8::Local<T>` is more like
// `js::napi::local_of<T>`.
export template <class Tag>
class value_of : public value_specialization<Tag>::type {
	private:
		using handle_type = value_specialization<Tag>::type;

	public:
		using handle_type::handle_type;

		// For example: `value_of<string_tag_of<char>>` -> `value_of<string_tag>`
		// NOLINTNEXTLINE(google-explicit-constructor)
		value_of(const handle_type& handle) :
				handle_type{handle} {}

		template <std::convertible_to<tag_to_v8<Tag>> Type>
		// NOLINTNEXTLINE(google-explicit-constructor)
		operator v8::Local<Type>() const {
			return std::bit_cast<v8::Local<Type>>(v8::Local<v8::Data>{*this});
		}
};

template <class Type>
value_of(auto, v8::Local<Type>, auto...) -> value_of<v8_to_tag<Type>>;

template <class Tag>
struct value_specialization : value_specialization<typename Tag::tag_type> {};

template <>
struct value_specialization<boolean_tag> : std::type_identity<class value_for_boolean> {};

template <>
struct value_specialization<number_tag> : std::type_identity<class value_for_number> {};

template <>
struct value_specialization<string_tag> : std::type_identity<class value_for_string> {};

template <>
struct value_specialization<string_tag_of<char>> : std::type_identity<class value_for_string_one_byte> {};

template <>
struct value_specialization<string_tag_of<char16_t>> : std::type_identity<class value_for_string_two_byte> {};

template <>
struct value_specialization<symbol_tag> : std::type_identity<class value_for_symbol> {};

template <>
struct value_specialization<bigint_tag> : std::type_identity<class value_for_bigint> {};

template <>
struct value_specialization<bigint_tag_of<std::int64_t>> : std::type_identity<class value_for_bigint_i64> {};

template <>
struct value_specialization<date_tag> : std::type_identity<class value_for_date> {};

template <>
struct value_specialization<external_tag> : std::type_identity<class value_for_external> {};

// TODO: value_for_record
template <>
struct value_specialization<object_tag> : std::type_identity<class value_for_object> {};

template <>
struct value_specialization<list_tag> : std::type_identity<class value_for_object> {};

template <>
struct value_specialization<data_block_tag> : std::type_identity<class value_for_data_block> {};

template <>
struct value_specialization<array_buffer_tag> : std::type_identity<class value_for_array_buffer> {};

template <>
struct value_specialization<shared_array_buffer_tag> : std::type_identity<class value_for_shared_array_buffer> {};

template <class Type>
class value_for_array_buffer_view;

template <class Tag>
struct value_specialization<typed_array_tag_of<Tag>>
		: std::type_identity<value_for_array_buffer_view<tag_to_v8<typed_array_tag_of<Tag>>>> {};

template <>
struct value_specialization<data_view_tag>
		: std::type_identity<value_for_array_buffer_view<v8::DataView>> {};

} // namespace js::iv8

// Specialization for `js::forward`. Makes `js::forward{value_of<Tag>}` infer `js::forward<..., Tag>`.
namespace js {
template <class Tag>
struct forward_tag_for<iv8::value_of<Tag>> : std::type_identity<Tag> {};
} // namespace js
