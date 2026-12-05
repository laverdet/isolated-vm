export module auto_js:primitive.accept;
import :functional;
import :intrinsics.error;
import :primitive.types;
import :transfer;
import std;
import util;

namespace js {

// Static value acceptor
template <class Tag, auto Value>
struct accept_as_constant {
		constexpr auto operator()(Tag /*tag*/, visit_holder /*visit*/, const auto& /*subject*/) const -> decltype(Value) {
			return Value;
		}

		consteval static auto accept_tags_of() { return std::tuple{Tag{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

// Lossless value acceptor
template <class Tag, class Type>
struct accept_without_narrowing {
		constexpr auto operator()(Tag /*tag*/, visit_holder /*visit*/, auto&& subject) const -> Type {
			return Type{std::forward<decltype(subject)>(subject)};
		}

		consteval static auto accept_tags_of() { return std::tuple{Tag{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

// Generic casting acceptor. It throws if the value cannot be safely cast.
template <template <class> class TagOf, class Canonical, class Type>
struct accept_with_cast {
	private:
		// nb: For example, `number_of_tag<double>`
		using covariant_tag_type = TagOf<Type>;
		// nb: For example, `number_tag`
		using contravariant_tag_type = covariant_tag_type::tag_type;

	public:
		constexpr auto operator()(this const auto& self, contravariant_tag_type /*tag*/, visit_holder /*visit*/, auto&& subject) -> Type {
			return self.cast(std::type_identity<Canonical>{}, std::forward<decltype(subject)>(subject));
		}

		template <class Subject>
		constexpr auto operator()(this const auto& self, TagOf<Subject> /*tag*/, visit_holder /*visit*/, auto&& subject) -> Type {
			return self.cast(std::type_identity<Subject>{}, std::forward<decltype(subject)>(subject));
		}

		constexpr auto operator()(this const auto& self, covariant_tag<covariant_tag_type> tag, visit_holder visit, auto&& subject) -> Type {
			return self(*tag, visit, std::forward<decltype(subject)>(subject));
		}

		consteval static auto accept_tags_of() { return std::tuple{contravariant_tag_type{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }

	private:
		[[nodiscard]] constexpr auto cast(std::type_identity<Type> /*tag*/, auto&& subject) const -> Type {
			return Type{std::forward<decltype(subject)>(subject)};
		}

		template <class Accept, class Subject>
		[[nodiscard]] constexpr auto cast(this const Accept& /*self*/, std::type_identity<Subject> /*tag*/, auto&& subject) -> Type {
			auto value = Subject{std::forward<decltype(subject)>(subject)};
			if constexpr (requires { Type{value}; }) {
				return Type{value};
			} else if constexpr (util::safe_numeric_conversion_v<Subject, Type>) {
				return static_cast<Type>(value);
			} else if constexpr (js::accept_allows_throw<Accept>) {
				auto coerced = static_cast<Type>(value);
				if (static_cast<Subject>(coerced) != value) {
					throw js::range_error{"Could not cast value {}", value};
				}
				return coerced;
			} else {
				static_assert(false, "cannot guarantee runtime cast");
			}
		}
};

// `undefined` & `null`
template <>
struct accept<void, undefined> : accept_as_constant<undefined_tag, undefined{}> {};

template <>
struct accept<void, null> : accept_as_constant<null_tag, null{}> {};

// `boolean`
template <>
struct accept<void, bool> : accept_without_narrowing<boolean_tag, bool> {};

// `number` types
template <>
struct accept<void, double> : accept_with_cast<number_tag_of, double, double> {};

template <>
struct accept<void, std::int8_t> : accept_with_cast<number_tag_of, double, std::int8_t> {};

template <>
struct accept<void, std::int16_t> : accept_with_cast<number_tag_of, double, std::int16_t> {};

template <>
struct accept<void, std::int32_t> : accept_with_cast<number_tag_of, double, std::int32_t> {};

template <>
struct accept<void, std::uint8_t> : accept_with_cast<number_tag_of, double, std::uint8_t> {};

template <>
struct accept<void, std::uint16_t> : accept_with_cast<number_tag_of, double, std::uint16_t> {};

template <>
struct accept<void, std::uint32_t> : accept_with_cast<number_tag_of, double, std::uint32_t> {};

// `string` types
template <class Char>
struct accept_with_casted_string {
	private:
		using value_type = std::basic_string<Char>;

	public:
		template <class Accept>
		constexpr auto operator()(this const Accept& self, string_tag /*tag*/, visit_holder visit, auto&& subject) -> value_type {
			return self(string_tag_of<char16_t>{}, visit, std::forward<decltype(subject)>(subject));
		}

		constexpr auto operator()(string_tag_of<Char> /*tag*/, visit_holder /*visit*/, auto&& subject) const -> value_type {
			return value_type{std::forward<decltype(subject)>(subject)};
		}

		constexpr auto operator()(covariant_tag<string_tag_of<Char>> /*tag*/, visit_holder /*visit*/, auto&& subject) const -> value_type {
			return value_type{std::forward<decltype(subject)>(subject)};
		}

		template <class Accept, class Subject>
		constexpr auto operator()(this const Accept& self, string_tag_of<Subject> /*tag*/, visit_holder /*visit*/, auto&& subject) -> value_type {
			return self.cast(std::type_identity<Subject>{}, std::forward<decltype(subject)>(subject));
		}

		consteval static auto accept_tags_of() { return std::tuple{string_tag{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }

	private:
		template <class Accept, class Subject>
		constexpr auto cast(this const Accept& self, std::type_identity<Subject> tag, auto&& subject) -> value_type {
			return self.cast(tag, std::basic_string_view{std::basic_string<Subject>{std::forward<decltype(subject)>(subject)}});
		}

		template <class Accept, class Subject>
		constexpr auto cast(this const Accept& /*self*/, std::type_identity<Subject> /*tag*/, std::basic_string_view<Subject> subject) -> value_type {
			static_assert(js::accept_allows_throw<Accept> || type<Char> != type<char> || type<Subject> == type<char>, "cannot guarantee runtime cast");
			try {
				return util::transcode_string<Char>(subject);
			} catch (const std::range_error& /*error*/) {
				throw js::range_error{u"String contains characters outside of Latin-1"};
			}
		}

		template <class Subject, auto Value>
		constexpr auto cast(this const auto& /*self*/, std::type_identity<Subject> /*tag*/, util::constant_wrapper_view<Value> /*subject*/) -> value_type {
			using transcoded_type = decltype(util::transcode_string<Char>(std::cw<Value>));
			return value_type{transcoded_type::value.value};
		}
};

template <class Char>
struct accept<void, std::basic_string<Char>> : accept_with_casted_string<Char> {};

// `std::optional` allows `undefined` in addition to the next acceptor
template <class Meta, class Type>
struct accept<Meta, std::optional<Type>> : accept<Meta, Type> {
		using accept_type = accept<Meta, Type>;
		using accept_type::accept_type;

		using accept_type::operator();
		constexpr auto operator()(undefined_tag /*tag*/, visit_holder /*visit*/, const auto& /*subject*/) const -> std::optional<Type> {
			return std::nullopt;
		}

		consteval static auto accept_tags_of() { return std::tuple_cat(accept_tags_of_v<accept_type>, std::tuple<undefined_tag>{}); }
};

// `std::expected` is abused to provide an undefined case similar to `std::optional`, but only when
// `undefined_in_tag` is passed. This detects missing object properties, as as opposed to
// `undefined` properties.
template <class Meta, class Type>
struct accept<Meta, std::expected<Type, undefined_in_tag>> : accept<Meta, Type> {
		using accept_type = accept<Meta, Type>;
		using value_type = std::expected<Type, undefined_in_tag>;
		using accept_type::accept_type;

		using accept_type::operator();

		constexpr auto operator()(undefined_in_tag tag, visit_holder /*visit*/, const auto& /*subject*/) const -> value_type {
			return value_type{std::unexpect, tag};
		}

		constexpr auto operator()(Type&& target) const -> value_type {
			return value_type{std::in_place, std::move(target)};
		}
};

// Accepting a pointer uses the reference acceptor, while also accepting `null`
// TODO: Clean up `parameter_transfer_as_t`
template <class Meta, class Type>
struct accept<Meta, Type*> : accept<Meta, functional::parameter_transfer_as_t<Type&>> {
		using accept_type = accept<Meta, functional::parameter_transfer_as_t<Type&>>;
		using accept_type::accept_type;

		using accept_type::operator();

		constexpr auto operator()(null_tag /*tag*/, visit_holder /*visit*/, const auto& /*subject*/) const -> Type* {
			return nullptr;
		}

		constexpr auto operator()(Type& target) const -> Type* {
			return std::addressof(target);
		}
};

} // namespace js
