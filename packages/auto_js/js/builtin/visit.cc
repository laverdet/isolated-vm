export module auto_js:builtin.visit;
import :intrinsics.array_buffer;
import :intrinsics.bigint;
import :intrinsics.date;
import :intrinsics.primitive;
import :variant.visit;
import std;
import util;

namespace js {

// The most basic of visitors which passes along a value with the tag supplied in the template.
template <class Tag>
struct visit_value_tagged {
		template <class Accept>
		constexpr auto operator()(auto&& subject, const Accept& accept) const -> accept_target_t<Accept> {
			return accept(Tag{}, *this, std::forward<decltype(subject)>(subject));
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

// `undefined` & `null`
template <>
struct visit<void, undefined> : visit_value_tagged<undefined_tag> {};

template <>
struct visit<void, null> : visit_value_tagged<null_tag> {};

// `boolean`
template <>
struct visit<void, bool> : visit_value_tagged<boolean_tag> {};

// `number`
template <>
struct visit<void, double> : visit_value_tagged<number_tag_of<double>> {};

template <>
struct visit<void, std::int8_t> : visit_value_tagged<number_tag_of<std::int8_t>> {};
template <>
struct visit<void, std::int16_t> : visit_value_tagged<number_tag_of<std::int16_t>> {};
template <>
struct visit<void, std::int32_t> : visit_value_tagged<number_tag_of<std::int32_t>> {};

template <>
struct visit<void, std::uint8_t> : visit_value_tagged<number_tag_of<std::uint8_t>> {};
template <>
struct visit<void, std::uint16_t> : visit_value_tagged<number_tag_of<std::uint16_t>> {};
template <>
struct visit<void, std::uint32_t> : visit_value_tagged<number_tag_of<std::uint32_t>> {};

// `bigint`
template <>
struct visit<void, bigint> : visit_value_tagged<bigint_tag_of<bigint>> {};

template <>
struct visit<void, std::int64_t> : visit_value_tagged<bigint_tag_of<std::int64_t>> {};

template <>
struct visit<void, std::uint64_t> : visit_value_tagged<bigint_tag_of<std::uint64_t>> {};

// `date`
template <>
struct visit<void, js_clock::time_point> : visit_value_tagged<date_tag> {};

// `string`
template <class Char>
struct visit<void, std::basic_string<Char>> : visit_value_tagged<string_tag_of<Char>> {};

template <class Char>
struct visit<void, std::basic_string_view<Char>> : visit_value_tagged<string_tag_of<Char>> {};

// Constant string visitor
template <std::integral Char, std::size_t Extent>
// NOLINTNEXTLINE(modernize-avoid-c-arrays)
struct visit<void, Char[ Extent ]> {
		template <class Accept>
		// NOLINTNEXTLINE(modernize-avoid-c-arrays)
		constexpr auto operator()(const Char (&subject)[ Extent ], const Accept& accept) const -> accept_target_t<Accept> {
			return accept(string_tag_of<Char>{}, *this, std::basic_string_view<Char>{subject, Extent - 1});
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

// NOLINTNEXTLINE(modernize-avoid-c-arrays)
template <std::integral Char, std::size_t Extent, util::fixed_value<Char[ Extent ]> Value>
struct visit<void, util::constant_wrapper<Value>> {
		using value_type = std::remove_cvref_t<typename util::constant_wrapper<Value>::value_type>;
		using visit_type = visit<void, value_type>;

		template <class Accept>
		constexpr auto operator()(const util::constant_wrapper<Value>& subject, const Accept& accept) const -> accept_target_t<Accept> {
			return accept(string_tag_of<Char>{}, *this, subject);
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

// Constant boolean visitor
template <util::fixed_value<bool> Value>
struct visit<void, util::constant_wrapper<Value>> {
		template <class Accept>
		constexpr auto operator()(const util::constant_wrapper<Value>& /*subject*/, const Accept& accept) const -> accept_target_t<Accept> {
			return accept(boolean_tag{}, *this, Value.value);
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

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

// `std::optional` visitor may yield `undefined`
template <class Meta, class Type>
struct visit<Meta, std::optional<Type>> : visit<Meta, Type> {
		using visit_type = visit<Meta, Type>;
		using visit_type::visit_type;

		template <class Accept>
		constexpr auto operator()(auto&& subject, const Accept& accept) -> accept_target_t<Accept> {
			if (subject) {
				return util::invoke_as<visit_type>(*this, *std::forward<decltype(subject)>(subject), accept);
			} else {
				return accept(undefined_tag{}, *this, undefined{});
			}
		}
};

// `std::pair` uses `first` & `second` visitors
// TODO: Revisit whether or not `first` & `second` make sense or if `operator()` should be the only
// way to do this.
template <class Meta, class Key, class Value>
struct visit<Meta, std::pair<Key, Value>> {
		constexpr explicit visit(auto* transfer) :
				first{transfer},
				second{transfer} {}

		template <class Accept>
		constexpr auto operator()(auto&& subject, const Accept& accept) const -> accept_target_t<Accept> {
			return {
				first(std::forward<decltype(subject)>(subject).first, accept.first),
				second(std::forward<decltype(subject)>(subject).second, accept.second),
			};
		}

		consteval static auto types(auto recursive) -> auto {
			return visit<Meta, Key>::types(recursive) + visit<Meta, Value>::types(recursive);
		}

		visit<Meta, Key> first;
		visit<Meta, Value> second;
};

// `std::any` holds a host object.
template <>
struct visit<void, std::any> : visit_value_tagged<host_object_tag> {};

} // namespace js
