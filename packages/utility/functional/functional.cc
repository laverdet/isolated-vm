export module util:functional;
export import :functional.bind;
export import :functional.c_function_ref;
export import :functional.elide;
export import :functional.function_ref;
export import :functional.invoke_regular;
export import :functional.move_only_function;
import std;

namespace util {

// https://en.cppreference.com/w/cpp/utility/variant/visit
export template <class... Visitors>
struct overloaded : Visitors... {
		using Visitors::operator()...;
};

// Projection which casts the underlying member to a given type
// Consider casting transfer operations over this one where possible. This follows the semantics of
// `static_cast`, silently truncating values.
export template <class Type, class Subject, class Member>
class cast_projection_t {
	private:
		using member_type = Member Subject::*;
		using subject_type = std::conditional_t<std::invocable<member_type, const Subject&>, const Subject&, Subject&&>;

	public:
		explicit constexpr cast_projection_t(member_type member) : member_{member} {}

		constexpr auto operator()(subject_type subject) const -> Type {
			return static_cast<Type>(std::invoke(member_, std::forward<subject_type>(subject)));
		}

	private:
		member_type member_;
};

export template <class Type, class Subject, class Member>
constexpr auto cast_projection(Member Subject::* member) -> cast_projection_t<Type, Subject, Member> {
	return cast_projection_t<Type, Subject, Member>{member};
}

// Hide `-Wunused-value` warnings
export constexpr auto unused = [](auto&& /*nothing*/) -> void {};

// Invoke the given callable as a base class of itself. cvref qualifiers are forwarded, so `Type` is
// expected to be unqualified.
export template <class Type, class From>
constexpr auto invoke_as(From&& func, auto&&... args)
	-> decltype(std::declval<apply_cvref_t<From, Type>>()(std::declval<decltype(args)>()...)) {
	return static_cast<apply_cvref_t<From, Type>>(std::forward<decltype(func)>(func))(std::forward<decltype(args)>(args)...);
}

// Invoke the given callable using an explicit and possibly shadowed `operator()()` on a base class,
// but without erasing the pointer type for deduced `this`. The syntax here is messy, and
// `InvokeAsType_` can be shadowed by the base class. Also, clang has some really spooky behavior
// which is resolved by breaking out invocations to deduced-this instances.
export template <class InvokeAsType_>
constexpr auto invoke_this_as(auto&& func, auto&&... args)
	// This is functionally the same as ` -> decltype(auto)` but works around the error:
	// 'invoke_as<...>' with deduced return type cannot be used before it is defined
	-> decltype(std::declval<decltype(func)>().InvokeAsType_::operator()(std::declval<decltype(args)>()...)) {
	return std::forward<decltype(func)>(func).InvokeAsType_::operator()(std::forward<decltype(args)>(args)...);
}

// Invoke the given function with each value in a pack. The first parameter is a value and the
// second parameter is a continuation thunk. If it reaches the end it will invoke the function with
// no parameters, returning that result.
export constexpr auto template_traverse(auto values_pack, const auto& invoke) -> decltype(auto) {
	const auto fold = util::overloaded{
		[ & ] -> decltype(auto) { return invoke(); },
		[ & ](this const auto& self, auto value, auto... values) -> decltype(auto) {
			return invoke(value, [ & ] -> decltype(auto) { return self(values...); });
		},
	};
	const auto [... values ] = values_pack;
	return fold(values...);
}

// Fold operation for template packs. If the pack is empty then `identity` is returned. Otherwise
// `identity` is ignored.
export constexpr auto template_fold(auto values_pack, auto identity, const auto& invoke) -> decltype(auto) {
	const auto fold = util::overloaded{
		[ & ] -> decltype(auto) { return identity; },
		[ & ](auto left) -> decltype(auto) { return left; },
		[ & ](this const auto& self, auto left, auto right, auto... values) -> decltype(auto) {
			return self(invoke(left, right), values...);
		},
	};
	const auto [... values ] = values_pack;
	return fold(values...);
};

// Template pack reducer
export constexpr auto template_reduce(auto values_pack, auto accumulator, const auto& invoke) -> decltype(auto) {
	const auto reduce = util::overloaded{
		[ & ](auto accumulator) -> decltype(auto) { return accumulator; },
		[ & ](this const auto& self, auto accumulator, auto value, auto... values) -> decltype(auto) {
			return self(invoke(accumulator, value), values...);
		},
	};
	const auto [... values ] = values_pack;
	return reduce(accumulator, values...);
};

// Invoke the given function with the constant expression matching a runtime value.
export constexpr auto template_switch(const auto& value, auto case_pack, auto invoke) -> decltype(auto) {
	auto dispatch = [ & ](this const auto& self, auto case_, auto... cases) -> decltype(auto) {
		if (value == case_) {
			return invoke(case_);
		} else {
			if constexpr (sizeof...(cases) == 0) {
				// default
				return invoke();
			} else {
				return self(cases...);
			}
		}
	};
	const auto [... cases ] = case_pack;
	// NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage)
	return dispatch(cases...);
}

// It seems like this should work but clang 22.1.6 throws this error:
// /workspace/packages/auto_js/js/assertions.cc:37:15: error: static assertion expression is not an integral constant expression
//    37 | static_assert(transfer<double>(std::variant<int, double>{1.1}) == 1.1);
//       |               ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// /workspace/packages/utility/functional/functional.cc:73:11: note: subobject of type 'const util::overloaded<(lambda at /workspace/packages/utility/functional/functional.cc:85:4), (lambda at /workspace/packages/utility/functional/functional.cc:86:4)> &const' is not initialized
//    73 |                         return invoke(value, [ & ] -> decltype(auto) { return self(values...); });
//
// export constexpr auto template_switch(const auto& value, auto case_pack, auto invoke) -> decltype(auto) {
// 	return template_traverse(
// 		case_pack,
// 		util::overloaded{
// 			[ & ](auto case_, auto next) -> decltype(auto) { return value == case_ ? invoke(case_) : next(); },
// 			[ & ] -> decltype(auto) { return invoke(); },
// 		}
// 	);
// }

// libc++'s `std::reference_wrapper` causes a template instantiation while looking for
// `result_type`. That breaks our transfer machinery.
export template <class Type>
class reference_wrapper {
	public:
		// NOLINTNEXTLINE(google-explicit-constructor)
		constexpr reference_wrapper(Type& value) : value_{&value} {}

		constexpr auto operator()(auto&&... args) const
			-> decltype(std::declval<Type&>()(std::declval<decltype(args)>()...)) {
			return (*value_)(std::forward<decltype(args)>(args)...);
		}

		constexpr auto get() const -> Type& { return *value_; }

	private:
		Type* value_;
};

// Wrapper allowing the return of temporaries from `operator->()`
export template <class Type>
class pointer_delegate {
	public:
		constexpr explicit pointer_delegate(const Type& value) : value{value} {}
		constexpr explicit pointer_delegate(Type&& value) : value{std::move(value)} {}
		constexpr auto operator*() -> Type& { return value; }
		constexpr auto operator*() const -> const Type& { return value; }
		constexpr auto operator->() -> Type* { return &value; }
		constexpr auto operator->() const -> const Type* { return &value; }

	private:
		Type value;
};

} // namespace util
