export module auto_js:transfer;
export import :accept;
export import :tag;
export import :transfer.types;
export import :visit;
import :intrinsics.error;
import std;
import util;

namespace js {

// Tag message descriptions for error messages.
constexpr auto message_for_tag = util::overloaded{
	[](bigint_tag /*tag*/) -> auto { return util::str<u"bigint">; },
	[](bigint_tag_of<std::int64_t> /*tag*/) -> auto { return util::str<u"bigint[int64]">; },
	[](boolean_tag /*tag*/) -> auto { return util::str<u"boolean">; },
	[](null_tag /*tag*/) -> auto { return util::str<u"null">; },
	[](number_tag /*tag*/) -> auto { return util::str<u"number">; },
	[](number_tag_of<std::int32_t> /*tag*/) -> auto { return util::str<u"number[int32]">; },
	[](string_tag /*tag*/) -> auto { return util::str<u"string">; },
	[](string_tag_of<char> /*tag*/) -> auto { return util::str<u"string[latin1]">; },
	[](symbol_tag /*tag*/) -> auto { return util::str<u"symbol">; },
	[](undefined_tag /*tag*/) -> auto { return util::str<u"undefined">; },
	[](value_tag /*tag*/) -> auto { return util::str<u"value">; },

	[](array_buffer_tag /*tag*/) -> auto { return util::str<u"ArrayBuffer">; },
	[](array_buffer_view_tag /*tag*/) -> auto { return util::str<u"array buffer view">; },
	[](data_block_tag /*tag*/) -> auto { return util::str<u"data block">; },
	[](data_view_tag /*tag*/) -> auto { return util::str<u"DataView">; },
	[](date_tag /*tag*/) -> auto { return util::str<u"Date">; },
	[](error_tag /*tag*/) -> auto { return util::str<u"Error">; },
	[](external_tag /*tag*/) -> auto { return util::str<u"external">; },
	[](host_object_tag /*tag*/) -> auto { return util::str<u"host object">; },
	[](function_tag /*tag*/) -> auto { return util::str<u"function">; },
	[](list_tag /*tag*/) -> auto { return util::str<u"Array">; },
	[](object_tag /*tag*/) -> auto { return util::str<u"object">; },
	[](promise_tag /*tag*/) -> auto { return util::str<u"Promise">; },
	[](shared_array_buffer_tag /*tag*/) -> auto { return util::str<u"SharedArrayBuffer">; },
	[](typed_array_tag /*tag*/) -> auto { return util::str<u"TypedArray">; },
	[](vector_tag /*tag*/) -> auto { return util::str<u"array">; },
};

template <class Accept>
constexpr auto expected_tag_message() {
	using accept_tag_type = std::remove_cv_t<decltype(accept_tags_of_v<Accept>)>;
	if constexpr (std::tuple_size_v<accept_tag_type> == 0) {
		return util::str<u"unknown">;
	} else {
		constexpr auto [... rest, last ] = util::make_type_pack(type<accept_tag_type>);
		if constexpr (sizeof...(rest) == 0) {
			return message_for_tag(type_t<last>{});
		} else {
			// "a", "a or b", "a, b or c", ...
			constexpr auto [... tags, second_to_last ] = util::type_pack{rest...};
			constexpr auto a_b_c = (util::str<u""> + ... + (message_for_tag(type_t<tags>{}) + util::str<u", ">));
			constexpr auto d_or_e = message_for_tag(type_t<second_to_last>{}) + util::str<u" or "> + message_for_tag(type_t<last>{});
			return a_b_c + d_or_e;
		}
	}
}

// Default `accept` passthrough `Wrap`
struct accept_pass {
		template <class Accept>
		using accept = Accept;
};

// `Wrap` for `accept` which throws on unknown values
struct accept_with_throw {
		template <class Accept>
		struct accept_throw;
		template <class Accept>
		using accept = accept_throw<Accept>;
};

// Adds fallback acceptor which throws on unknown values
template <class Accept>
struct accept_with_throw::accept_throw : Accept {
		using accept_target_type = accept_target_t<Accept>;
		using Accept::Accept;
		constexpr static auto accept_allows_throw = true;

		using Accept::operator();
		constexpr auto operator()(auto tag, auto& visit, auto&& subject) const -> accept_target_type
			requires(!std::invocable<const Accept&, decltype(tag), decltype(visit), decltype(subject)>) {
			throw js::type_error{util::str<u"expected "> + expected_tag_message<Accept>() + util::str<u", but got "> + message_for_tag(tag)};
		}
};

// Instantiates `visit` and `accept` and automatically pass the `this` pointer as the first
// constructor argument.
template <class Visit, class Accept, class... Types>
struct transfer_holder : Types..., Visit, Accept {
	private:
		template <std::size_t... VisitIndex, std::size_t... AcceptIndex>
		explicit constexpr transfer_holder(
			std::index_sequence<VisitIndex...> /*visit_index*/,
			auto visit_args,
			std::index_sequence<AcceptIndex...> /*accept_index*/,
			auto accept_args
		) :
				Types{this}...,
				// NOLINTNEXTLINE(bugprone-use-after-move)
				Visit{this, std::get<VisitIndex>(std::move(visit_args))...},
				// NOLINTNEXTLINE(bugprone-use-after-move)
				Accept{this, std::get<AcceptIndex>(std::move(accept_args))...} {}

	public:
		// nb: Base class constructors do not perform return value optimization, so `util::elide` will
		// not work here.
		template <class... VisitArgs, class... AcceptArgs>
		explicit constexpr transfer_holder(
			std::tuple<VisitArgs...> visit_args,
			std::tuple<AcceptArgs...> accept_args
		) :
				transfer_holder{
					std::make_index_sequence<sizeof...(VisitArgs)>{},
					std::move(visit_args),
					std::make_index_sequence<sizeof...(AcceptArgs)>{},
					std::move(accept_args),
				} {}
};

// Lookp up acceptor `accept_reference_type`
template <class Accept>
struct select_accept_reference_type : std::type_identity<void> {};

template <class Accept>
	requires requires { typename Accept::accept_reference_type; }
struct select_accept_reference_type<Accept> : std::type_identity<typename Accept::accept_reference_type> {};

// Transfer a JavaScript value from one domain to another
template <class Type, class Wrap, class... VisitArgs, class... AcceptArgs>
constexpr auto transfer_with(
	auto&& value,
	std::tuple<VisitArgs...> visit_args,
	std::tuple<AcceptArgs...> accept_args
) -> Type {
	using subject_type = std::remove_cvref_t<decltype(value)>;
	using select_visit_type = select_visit<subject_type, std::remove_cvref_t<VisitArgs>...>;
	using visit_subject_type = select_visit_type::subject_type;

	// compose accept type
	using select_accept_type = select_accept<std::remove_cvref_t<Type>, std::remove_cvref_t<AcceptArgs>...>;
	using accept_target_type = select_accept_type::target_type;
	using accept_meta_type = accept_meta_holder<Wrap, accept_property_subject_t<visit_subject_type>>;
	using accept_type = select_accept_value<accept_meta_type, Type, std::remove_cvref_t<AcceptArgs>...>;
	using accept_reference_type = select_accept_reference_type<accept_type>::type;

	// compose visit type
	using accept_property_subject_type = accept_property_subject_t<accept_target_type>;
	using visit_meta_type = visit_meta_holder<visit_subject_type, accept_property_subject_type, accept_reference_type>;
	using visit_type = select_visit_type::template visit<visit_meta_type, subject_type>;

	// cast subject to `T&&` or `const T&`. otherwise the `auto&&` parameters will accept too many
	// value categories.
	using subject_value_type = type_t<[] consteval -> auto {
		using value_type = decltype(value);
		if constexpr (std::is_rvalue_reference_v<value_type>) {
			// `T&&`
			return type<std::remove_cvref_t<value_type>&&>;
		} else {
			// `const T&`
			return type<const std::remove_cvref_t<value_type>&>;
		}
	}()>;

	// extract shared types from `accept` & `visit`. this allows acceptors to share, for example,
	// multiple same-named key property getters accessed from different unrelated acceptors.
	constexpr auto [... accept_types ] = accept_type::types(util::type_pack{});
	constexpr auto [... visit_types ] = visit_type::types(util::type_pack{});
	constexpr auto [... unique_types ] = util::pack_unique(accept_types..., visit_types...);

	auto visit_and_accept = transfer_holder<visit_type, accept_type, type_t<unique_types>...>{std::move(visit_args), std::move(accept_args)};
	// NOLINTNEXTLINE(misc-const-correctness)
	visit_type& visit = visit_and_accept;
	const accept_type& accept = visit_and_accept;
	return visit(subject_value_type(std::forward<decltype(value)>(value)), accept);
}

// Transfer "out" to a stateless acceptor.
template <class Type, class Wrap>
constexpr auto transfer_out_ = [](auto&& value, auto&& visit_env, auto&&... visit_args) constexpr -> Type {
	return transfer_with<Type, Wrap>(
		std::forward<decltype(value)>(value),
		std::forward_as_tuple(
			std::forward<decltype(visit_env)>(visit_env),
			std::forward<decltype(visit_args)>(visit_args)...
		),
		std::tuple{}
	);
};

export template <class Type>
constexpr auto transfer_out = transfer_out_<Type, accept_with_throw>;

export template <class Type>
constexpr auto transfer_out_strict = transfer_out_<Type, accept_pass>;

// Transfer "in" from a stateless visitor.
template <class Type, class Wrap>
constexpr auto transfer_in_ = [](auto&& value, auto&& accept_env, auto&&... accept_args) constexpr -> Type {
	return transfer_with<Type, Wrap>(
		std::forward<decltype(value)>(value),
		std::tuple{},
		std::forward_as_tuple(
			std::forward<decltype(accept_env)>(accept_env),
			std::forward<decltype(accept_args)>(accept_args)...
		)
	);
};

// gcc 16 chokes on this:
// /workspace/packages/auto_js/napi/transfer/accept.cc:378:48: internal compiler error: canonical
// types differ for identical types ‘const js::<lambda(auto:10&&, auto:11&&, auto:12&&
// ...)>@napi_js’ and ‘const js::<lambda(auto:10&&, auto:11&&, auto:12&& ...)>@napi_js’
//   378 |         js::transfer_in<object_assign_delegate>(std::move(source), env, object_assign_delegate{self});
//       |         ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// export template <class Type>
// constexpr auto transfer_in = transfer_in_<Type, accept_with_throw>;

export template <class Type>
constexpr auto transfer_in(auto&& value, auto&& accept_env, auto&&... accept_args) -> Type {
	return transfer_with<Type, accept_with_throw>(
		std::forward<decltype(value)>(value),
		std::tuple{},
		std::forward_as_tuple(
			std::forward<decltype(accept_env)>(accept_env),
			std::forward<decltype(accept_args)>(accept_args)...
		)
	);
};

export template <class Type>
constexpr auto transfer_in_strict = transfer_in_<Type, accept_pass>;

// Transfer from one non-void context to another.
export template <class Type>
constexpr auto transfer(auto&& value) -> Type {
	return transfer_with<Type, accept_with_throw>(std::forward<decltype(value)>(value), std::tuple{}, std::tuple{});
}

export template <class Type>
constexpr auto transfer(auto&& value, auto&& visit_args, auto&& accept_args) -> Type {
	return transfer_with<Type, accept_with_throw>(
		std::forward<decltype(value)>(value),
		std::forward<decltype(visit_args)>(visit_args),
		std::forward<decltype(accept_args)>(accept_args)
	);
}

export template <class Type>
constexpr auto transfer_strict(auto&& value) -> Type {
	return transfer_with<Type, accept_pass>(std::forward<decltype(value)>(value), std::tuple{}, std::tuple{});
}

export template <class Type>
constexpr auto transfer_strict(auto&& value, auto&& visit_args, auto&& accept_args) -> Type {
	return transfer_with<Type, accept_pass>(
		std::forward<decltype(value)>(value),
		std::forward<decltype(visit_args)>(visit_args),
		std::forward<decltype(accept_args)>(accept_args)
	);
}

// Another unexplainable clang bug?
// call to immediate function '...' is not a constant expression
// template <class Type, class Wrap>
// constexpr auto transfer_ = util::overloaded{
// 	[](auto&& value) constexpr -> Type {
// 		return transfer_with<Type, Wrap>(std::forward<decltype(value)>(value), std::tuple{}, std::tuple{});
// 	},
// 	[](auto&& value, auto visit_args, auto accept_args) constexpr -> Type {
// 		return transfer_with<Type, Wrap>(
// 			std::forward<decltype(value)>(value),
// 			std::move(visit_args),
// 			std::move(accept_args)
// 		);
// 	},
// };

// export template <class Type>
// constexpr auto transfer = transfer_<Type, accept_with_throw>;

// export template <class Type>
// constexpr auto transfer_strict = transfer_<Type, accept_pass>;

} // namespace js
