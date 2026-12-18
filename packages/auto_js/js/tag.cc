export module auto_js:tag;
import std;

// Tag heirarchy helpers
template <class Tag, class Con = Tag>
struct tag_of : Tag {
		using tag_type = Tag;
};

template <class Tag>
struct con_tag_of : Tag {
		using tag_type = Tag;
		constexpr static auto contravariant = true;
};

export namespace js {

struct datum_tag {
		using tag_type = void;
};

struct value_tag : tag_of<datum_tag> {};
struct primitive_tag : tag_of<value_tag> {};

// null & undefined
struct null_tag : tag_of<primitive_tag> {};
struct undefined_tag : tag_of<primitive_tag> {};
// Represents a value which is not present in an object, as opposed to one that is defined but
// `undefined`.
struct undefined_in_tag : tag_of<undefined_tag> {};

// numerics
struct boolean_tag : tag_of<primitive_tag> {};
struct false_tag : tag_of<boolean_tag> {};
struct true_tag : tag_of<boolean_tag> {};

struct number_tag : tag_of<primitive_tag> {};
template <class Type> struct number_tag_of : con_tag_of<number_tag> {};

struct bigint_tag : tag_of<primitive_tag> {};
template <class Type> struct bigint_tag_of : con_tag_of<bigint_tag> {};

// string & symbol
struct name_tag : tag_of<primitive_tag> {};
struct symbol_tag : tag_of<name_tag> {};
struct string_tag : tag_of<name_tag> {};
// string_tag = we're not sure, utf16 to be safe
// string_tag_of<char> = latin1
// string_tag_of<char8_t> = utf8
// string_tag_of<char16_t> = utf16
template <class Type> struct string_tag_of : con_tag_of<string_tag> {};

// objects
struct object_tag : tag_of<value_tag> {};
struct error_tag : tag_of<object_tag> {};
struct external_tag : tag_of<object_tag> {};
struct host_object_tag : tag_of<object_tag> {};

// functions & classes
struct function_tag : tag_of<value_tag> {};
struct class_tag : tag_of<object_tag> {};
template <class Type>
struct class_tag_of : tag_of<class_tag> {};

// prototypes (v8 template)
struct prototype_tag : tag_of<datum_tag> {};
struct object_prototype_tag : tag_of<prototype_tag> {};
struct function_prototype_tag : tag_of<prototype_tag> {};
struct accessor_prototype_tag : tag_of<prototype_tag> {};

// `{}` & `[]`
struct record_tag : tag_of<object_tag> {};
struct dictionary_tag : tag_of<record_tag> {};
struct list_tag : tag_of<record_tag> {};

// Continuous packed array-like with integer keys and known (at runtime) length. Generally
// `arguments` or "trusted" arrays.
struct vector_tag : tag_of<object_tag> {};

// A vector of (statically) known size
template <std::size_t Size> struct vector_n_tag : tag_of<vector_tag> {};

// Tuple of elements, each possibly a different type. This a metatag which is not a member of the
// tag heirarchy.
template <std::size_t Element, class Tag = list_tag> struct tuple_tag {};

// An object whose property keys are known at compile time. Another metatag.
template <std::size_t Properties> struct struct_tag {};

// Other builtin objects
struct date_tag : tag_of<object_tag> {};
struct map_tag : tag_of<object_tag> {};
struct promise_tag : tag_of<object_tag> {};
struct set_tag : tag_of<object_tag> {};

// data blocks
struct data_block_tag : tag_of<object_tag> {};
struct array_buffer_tag : tag_of<data_block_tag> {};
struct shared_array_buffer_tag : tag_of<data_block_tag> {};

// `TypedArray` and `DataView` hidden superclass
struct array_buffer_view_tag : tag_of<object_tag> {};

// `DataView`
struct data_view_tag : tag_of<array_buffer_view_tag> {};

// `TypeArray` subclasses
// typed_array_tag_of<std::uint8_t> = Uint8Array
// typed_array_tag_of<js::uint8_clamped_t> = Uint8ClampedArray;
// typed_array_tag_of<float> = Float32Array
// typed_array_tag_of<double> = Float64Array
// ...etc
enum class float16_t : std::uint16_t {};
enum class uint8_clamped_t : unsigned char {};
struct typed_array_tag : tag_of<array_buffer_view_tag> {};

template <class Type>
struct typed_array_tag_of : tag_of<typed_array_tag> {};

// Covariant helper for `std::variant` types.
template <class Tag>
struct covariant_tag : Tag {
		constexpr auto operator*() const -> Tag { return {}; }
};

template <class Tag>
	requires Tag::contravariant
struct covariant_tag<Tag> {
		explicit constexpr covariant_tag(Tag /*tag*/) {}
		constexpr auto operator*() const -> Tag { return {}; }
};

} // namespace js
