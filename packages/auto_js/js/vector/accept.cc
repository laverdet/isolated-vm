export module auto_js:vector.accept;
import :transfer;
import :vector.vector_of;
import std;
import util;

namespace js {

// `std::array` can only accept a tuple of statically known size
template <class Type, std::size_t Size, class Accept>
struct accept_array : Accept {
		using accept_target_type = std::array<Type, Size>;
		using Accept::Accept;

		template <std::size_t VectorSize>
		constexpr auto operator()(vector_n_tag<VectorSize> /*tag*/, auto& visit, auto&& subject) const -> std::array<Type, Size> {
			const Accept& accept = *this;
			auto iterator = std::ranges::begin(subject);
			constexpr auto [... indices ] = util::sequence<Size>;
			return std::array<Type, Size>{
				// nb: Comma operator trick
				// NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage)
				(util::unused(indices), visit(*iterator++, accept))...
			};
		}

		template <std::size_t TupleSize>
		constexpr auto operator()(tuple_tag<TupleSize> /*tag*/, auto& visit, auto&& subject) const -> std::array<Type, Size> {
			const Accept& accept = *this;
			constexpr auto [... indices ] = util::sequence<TupleSize>;
			return std::array<Type, Size>{
				// NOLINTNEXTLINE(bugprone-use-after-move)
				visit(std::integral_constant<std::size_t, indices>{}, std::forward<decltype(subject)>(subject), accept)...,
			};
		}
};

// `std::vector` can accept all kinds of lists
template <class Type, class Accept>
struct accept_range : Accept {
	private:
		using value_type = std::ranges::range_value_t<Type>;

	public:
		using accept_target_type = Type;
		using Accept::Accept;

		constexpr auto operator()(list_tag /*tag*/, auto& visit, auto&& subject) const -> Type {
			const Accept& accept = *this;
			// nb: This doesn't check for string keys, so like `Object.assign([ 1 ], { foo: 2 })` might
			// yield `[ 1, 2 ]`
			auto [... size ] = util::maybe_range_size(subject);
			auto vector = Type{};
			(..., vector.reserve(size));
			for (auto&& entry : util::into_range(std::forward<decltype(subject)>(subject))) {
				vector.emplace_back(visit.second(std::forward<decltype(entry)>(entry).second, accept));
			}
			return vector;
		}

		constexpr auto operator()(vector_tag /*tag*/, auto& visit, auto&& subject) const -> Type {
			const Accept& accept = *this;
			auto [... size ] = util::maybe_range_size(subject);
			auto vector = Type{};
			(..., vector.reserve(size));
			for (auto&& entry : util::into_range(std::forward<decltype(subject)>(subject))) {
				vector.emplace_back(visit(std::forward<decltype(entry)>(entry), accept));
			}
			return vector;
		}

		template <std::size_t Size>
		constexpr auto operator()(tuple_tag<Size> /*tag*/, auto& visit, auto&& subject) const -> Type {
			constexpr auto [... indices ] = util::sequence<Size>;
			const Accept& accept = *this;
			return util::make_inplace_container<Type>(
				visit(std::integral_constant<std::size_t, indices>{}, std::forward<decltype(subject)>(subject), accept)...
			);
		}
};

// `js::select_accept` helper for each container
template <class Element, class... Args>
struct select_accept_container {
		using target_type = select_accept<Element, Args...>::target_type;
		template <class Meta>
		using element_accept = select_accept_value<Meta, Element, Args...>;
};

// `js::select_accept` configurations
template <class Type, std::size_t Size, class... Args>
struct select_accept<std::array<Type, Size>, Args...> : select_accept_container<Type, Args...> {
		template <class Meta, class Target>
		using accept = accept_array<Type, Size, typename select_accept_container<Type, Args...>::template element_accept<Meta>>;
};

template <transferable_range Type, class... Args>
struct select_accept<Type, Args...> : select_accept_container<std::ranges::range_value_t<Type>, Args...> {
		template <class Meta, class Target>
		using accept = accept_range<Type, typename select_accept_container<std::ranges::range_value_t<Type>, Args...>::template element_accept<Meta>>;
};

// `std::array`
template <class Meta, std::size_t Size, class Type>
struct accept<Meta, std::array<Type, Size>> : accept_array<Type, Size, accept_value<Meta, Type>> {
		using accept_array<Type, Size, accept_value<Meta, Type>>::accept_array;
};

// Ranges
template <class Meta, transferable_range Type>
struct accept<Meta, Type> : accept_range<Type, accept_value<Meta, std::ranges::range_value_t<Type>>> {
		using accept_range<Type, accept_value<Meta, std::ranges::range_value_t<Type>>>::accept_range;
};

// Dictionary's accepts a properly-tagged subject or maybe even a struct
template <class Meta, class Tag, class Entry>
struct accept<Meta, vector_of<Tag, Entry>> {
	private:
		using accept_type = accept<Meta, Entry>;

	public:
		explicit constexpr accept(auto* transfer) : accept_{transfer} {}

		constexpr auto operator()(Tag /*tag*/, auto& visit, auto&& subject) const -> vector_of<Tag, Entry> {
			auto [... size ] = util::maybe_range_size(subject);
			auto vector = vector_of<Tag, Entry>{};
			(..., vector.reserve(size));
			for (auto&& entry : util::into_range(std::forward<decltype(subject)>(subject))) {
				vector.emplace_back(accept_(visit, std::forward<decltype(entry)>(entry)));
			}
			return vector;
		}

		template <std::size_t Size>
			requires(type<Tag> == type<dictionary_tag>)
		constexpr auto operator()(struct_tag<Size> /*tag*/, auto& visit, auto&& subject) const -> vector_of<Tag, Entry> {
			// nb: The value category of `subject` is forwarded to *each* visitor. Move operations should
			// keep this in mind and only move one member at time.
			constexpr auto [... indices ] = util::sequence<Size>;
			return vector_of<Tag, Entry>{
				std::in_place,
				// NOLINTNEXTLINE(bugprone-use-after-move)
				visit(std::integral_constant<std::size_t, indices>{}, std::forward<decltype(subject)>(subject), accept_)...,
			};
		}

		consteval static auto types(auto recursive) { return accept_type::types(recursive); }

	private:
		accept_type accept_;
};

// `std::pair` uses `first` & `second` acceptors. This corresponds to "entries" in a vector / array.
// TODO: Revisit whether or not `first` & `second` make sense or if `operator()` should be the only
// way to do this.
template <class Meta, class Key, class Value>
struct accept<Meta, std::pair<Key, Value>> {
		explicit constexpr accept(auto* transfer) :
				first{transfer},
				second{transfer} {}

		constexpr auto operator()(auto& visit, auto&& entry) const -> std::pair<Key, Value> {
			return std::pair{
				// NOLINTNEXTLINE(bugprone-use-after-move)
				visit.first(std::forward<decltype(entry)>(entry).first, first),
				// NOLINTNEXTLINE(bugprone-use-after-move)
				visit.second(std::forward<decltype(entry)>(entry).second, second),
			};
		}

		consteval static auto types(auto recursive) -> auto {
			return accept<Meta, Key>::types(recursive) + accept<Meta, Value>::types(recursive);
		}

		accept_value<Meta, Key> first;
		accept_value<Meta, Value> second;
};

} // namespace js
