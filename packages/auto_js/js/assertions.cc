// ninja -C build auto_isolated_js
#include <version>
import auto_js;
import std;
import util;
using namespace std::literals;
#if __clang_major__ >= 19

namespace js {

// Narrowing sanity check. We want to narrow in non-variant cases because if the visitor has a
// string and the acceptor wants a string_view, that should be fine. Or if v8 gives us a
// std::uint32_t and we want an std::int32_t then that is probably fine.
static_assert(transfer<std::int32_t>(1.0) == 1);
static_assert(transfer_strict<double>(std::int32_t{1}) == 1.0);
static_assert(transfer_strict<std::string>("hello"sv) == "hello"s);
static_assert(transfer_strict<std::string>(util::str<u"hello">) == "hello"s);
static_assert(transfer_strict<std::u16string>("hello"sv) == u"hello"s);
static_assert(transfer_strict<std::string>(util::str<"hello">) == "hello"s);
static_assert(transfer_strict<std::u16string>(util::str<u"hello">) == u"hello"s);
static_assert(transfer_strict<bool>(std::cw<true>));
static_assert(!transfer_strict<bool>(std::cw<false>));

// Variants
template <class Type>
constexpr auto variant_is_equal_to(const auto& variant, const Type& value) {
	const auto& underlying_variant = util::overloaded{
		[]<class... Types>(const std::variant<Types...>& variant) -> auto& { return variant; },
		[](const auto& variant) -> auto& { return *variant; },
	}(variant);
	constexpr auto [... types ] = []<class... Types>(const std::variant<Types...>& /*variant*/) -> auto {
		return util::type_pack<Types...>{};
	}(underlying_variant);
	if constexpr ((... || (type<reference_of<Type>> == types))) {
		using reference_type = reference_of<Type>;
		return std::holds_alternative<reference_type>(underlying_variant) && variant.references().at(std::get<reference_type>(underlying_variant)) == value;
	} else {
		return std::holds_alternative<Type>(underlying_variant) && std::get<Type>(underlying_variant) == value;
	}
}

static_assert(variant_is_equal_to(transfer_strict<std::variant<int, double>>(1.1), 1.1));
static_assert(transfer<double>(std::variant<int, double>{1.1}) == 1.1);
constexpr auto string_variant = std::variant<std::string>{"hello"};
constexpr auto visited_string = transfer<std::variant<undefined, std::string>>(string_variant);
static_assert(variant_is_equal_to(visited_string, "hello"s));
// TODO(?) fails: I might wait for reflection for the variant holes
// static_assert(variant_is_equal_to(transfer<std::variant<std::u16string>>("hello"s), u"hello"s));

// Recursive variants
static_assert(variant_is_equal_to(transfer<value_t>(bigint{1'234}), bigint{1'234}));
static_assert(variant_is_equal_to(transfer_strict<value_t>(bigint{1'234}), bigint{1'234}));
static_assert(variant_is_equal_to(transfer<value_t>(value_t{bigint{1'234}}), bigint{1'234}));
static_assert(variant_is_equal_to(transfer_strict<value_t>(value_t{bigint{1'234}}), bigint{1'234}));
static_assert(transfer<bigint>(value_t{bigint{1'234}}) == bigint{1'234});

// Optional
constexpr auto optional_value = transfer<std::optional<int>>(undefined{});
static_assert(optional_value == std::nullopt);
constexpr auto just_optional_value = transfer<std::optional<int>>(1);
static_assert(just_optional_value == 1);
static_assert(transfer<std::optional<double>>(1) == 1.0);

// Enumerations
enum class enum_test : std::int8_t {
	first,
	second,
	third,
};

template <>
struct enum_values<enum_test> {
		constexpr static auto values = std::array{
			std::pair{u"first", enum_test::first},
			std::pair{u"second", enum_test::second},
			std::pair{u"third", enum_test::third}
		};
};

static_assert(transfer<enum_test>(u"first"sv) == enum_test::first);
static_assert(transfer<enum_test>(u"second"sv) == enum_test::second);
static_assert(transfer<enum_test>(u"third"sv) == enum_test::third);

// Objects
struct object_literal_one {
		int integer{};

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"integer">, &object_literal_one::integer},
		};
};
struct object_literal {
		int integer{};
		double number{};
		std::string string;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"integer">, &object_literal::integer},
			js::struct_member{util::str<"number">, &object_literal::number},
			js::struct_member{util::str<"string">, &object_literal::string},
		};
};

// Non-variant strict version
constexpr auto object_numeric = transfer_strict<object_literal_one>(dictionary{
	std::in_place,
	std::pair{"integer"s, 1}
});
static_assert(object_numeric.integer == 1);

// Throwable values
using object_test_variant = std::variant<int, double, std::string>;
constexpr auto dictionary_values_test = [] -> auto {
	return dictionary{
		std::in_place,
		std::pair{"integer"s, object_test_variant{1}},
		std::pair{"number"s, object_test_variant{2.0}},
		std::pair{"string"s, object_test_variant{"hello"}},
	};
};
constexpr auto object_values_test = transfer<object_literal>(dictionary_values_test());
static_assert(object_values_test.integer == 1);
static_assert(object_values_test.number == 2.0);
static_assert(object_values_test.string == "hello");
static_assert(transfer<decltype(dictionary_values_test())>(object_values_test) == dictionary_values_test());

// Ensure custom acceptors work
struct specialized {
		constexpr auto operator==(const specialized& /*right*/) const -> bool { return true; };
};

template <>
struct accept<void, specialized> {
		constexpr auto operator()(object_tag /*tag*/, visit_holder /*visit*/, auto value) const -> specialized { return value; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

template <>
struct visit<void, specialized> {
		template <class Accept>
		constexpr auto operator()(specialized value, const Accept& accept) const -> accept_target_t<Accept> {
			return accept(object_tag{}, *this, value);
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

static_assert(transfer<specialized>(specialized{}) == specialized{});
static_assert(variant_is_equal_to(transfer<std::variant<specialized>>(specialized{}), specialized{}));

// Discriminated unions
struct union_alternative_one {
		std::string one;
		constexpr auto operator==(const union_alternative_one& right) const -> bool { return one == right.one; };

		constexpr static auto variant = discriminated_alternative{util::str<"type">, util::str<"one">};
		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"one">, &union_alternative_one::one},
		};
};

struct union_alternative_two {
		std::string two;
		constexpr auto operator==(const union_alternative_two& right) const -> bool { return two == right.two; };

		constexpr static auto variant = discriminated_alternative{util::str<"type">, util::str<"two">};
		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"two">, &union_alternative_two::two},
		};
};

using union_object = std::variant<union_alternative_one, union_alternative_two>;

constexpr auto discriminated_with_one = transfer<union_object>(dictionary{
	std::in_place,
	std::pair{"type"s, "one"s},
	std::pair{"one"s, "left"s},
});

constexpr auto discriminated_with_two = transfer<union_object>(dictionary{
	std::in_place,
	std::pair{"type"s, "two"s},
	std::pair{"two"s, "right"s},
});

static_assert(variant_is_equal_to(discriminated_with_one, union_alternative_one{.one = "left"s}));
static_assert(variant_is_equal_to(discriminated_with_two, union_alternative_two{.two = "right"s}));

// Visited union alternatives include their discriminant
constexpr auto union_dictionary_test = [] -> auto {
	return dictionary{
		std::in_place,
		std::pair{"type"s, "one"s},
		std::pair{"one"s, "left"s},
	};
};
static_assert(transfer<decltype(union_dictionary_test())>(union_alternative_one{.one = "left"s}) == union_dictionary_test());

// Boolean discriminants
struct union_alternative_on {
		std::string value;
		constexpr auto operator==(const union_alternative_on& right) const -> bool { return value == right.value; };

		constexpr static auto variant = discriminated_alternative{util::str<"enabled">, std::cw<true>};
		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"value">, &union_alternative_on::value},
		};
};

struct union_alternative_off {
		constexpr auto operator==(const union_alternative_off& /*right*/) const -> bool { return true; };

		constexpr static auto variant = discriminated_alternative{util::str<"enabled">, std::cw<false>};
		constexpr static auto struct_template = js::struct_template{};
};

using boolean_union_object = std::variant<union_alternative_on, union_alternative_off>;
using boolean_union_values = std::variant<bool, std::string>;

constexpr auto discriminated_with_on = transfer<boolean_union_object>(dictionary{
	std::in_place,
	std::pair{"enabled"s, boolean_union_values{true}},
	std::pair{"value"s, boolean_union_values{"engaged"s}},
});

constexpr auto discriminated_with_off = transfer<boolean_union_object>(dictionary{
	std::in_place,
	std::pair{"enabled"s, boolean_union_values{false}},
});

static_assert(variant_is_equal_to(discriminated_with_on, union_alternative_on{.value = "engaged"s}));
static_assert(variant_is_equal_to(discriminated_with_off, union_alternative_off{}));

constexpr auto boolean_union_dictionary_test = [] -> auto {
	return dictionary{
		std::in_place,
		std::pair{"enabled"s, boolean_union_values{true}},
		std::pair{"value"s, boolean_union_values{"engaged"s}},
	};
};
static_assert(transfer<decltype(boolean_union_dictionary_test())>(union_alternative_on{.value = "engaged"s}) == boolean_union_dictionary_test());

// `std::expected` visits as a variant of its value & error types
static_assert(transfer<std::string>(std::expected<std::string, double>{"hello"s}) == "hello"s);
static_assert(transfer<double>(std::expected<std::string, double>{std::unexpected{1.5}}) == 1.5);

} // namespace js

#endif
