export module auto_js:tuple.types;
import std;

namespace js {

// A `std::tuple` which is visited as `tuple_tag<Size, Tag>`. So,
// `js::tagged_tuple{dictionary_tag{}, std::pair{...}, ...}` is a constant dictionary type.
export template <class Tag, class... Types>
struct tagged_tuple : std::tuple<Types...> {
		explicit constexpr tagged_tuple(Tag /*tag*/, Types... values) :
				std::tuple<Types...>{std::move(values)...} {}
		using tag_type = Tag;
};

template <class Tag, class... Types>
tagged_tuple(Tag, Types...) -> tagged_tuple<Tag, Types...>;

} // namespace js

template <class Tag, class... Types>
struct std::tuple_size<js::tagged_tuple<Tag, Types...>> : std::integral_constant<std::size_t, sizeof...(Types)> {};

template <std::size_t Index, class Tag, class... Types>
struct std::tuple_element<Index, js::tagged_tuple<Tag, Types...>> : std::type_identity<Types... [ Index ]> {};
