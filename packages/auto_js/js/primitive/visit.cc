export module auto_js:primitive.visit;
import :primitive.types;
import :transfer;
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

} // namespace js
