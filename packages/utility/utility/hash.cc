export module util:utility.hash;
import std;

namespace util {

// Combine multiple hashes (constants from boost)
export constexpr auto combine_hashes(std::uint64_t first, auto... args) -> std::uint64_t {
	constexpr auto mix = [](std::uint64_t hash) -> std::uint64_t {
		constexpr auto mul = std::uint64_t{0xe98'46af'9b1a'615d};
		hash ^= hash >> 32;
		hash *= mul;
		hash ^= hash >> 32;
		hash *= mul;
		hash ^= hash >> 28;
		return hash;
	};
	(..., (first = mix(first + 0x9e37'79b9 + args)));
	return first;
}

// `std::hash` helpers
export template <class Type>
constexpr auto hash_identity(const Type& value) -> std::size_t {
	return std::hash<Type>{}(value);
}

export template <class Type>
constexpr auto hash_identity(std::span<Type> value) -> std::size_t {
	auto hash = std::size_t{0};
	for (const auto& element : value) {
		hash = combine_hashes(hash, std::hash<std::remove_cv_t<Type>>{}(element));
	}
	return hash;
}

export template <class Type>
constexpr auto hash_identity(const std::vector<Type>& value) -> std::size_t {
	// fails for bool, of course
	return hash_identity(std::span<const Type>{value});
}

// Dead simple `constexpr` hash for arbitrary data.
template <class Result>
struct fnv1a_hash_of {
		static_assert(std::is_integral_v<Result>);
		static_assert(std::is_unsigned_v<Result>);

		template <std::integral Type>
		constexpr auto operator()(std::span<const Type> data) const -> Result {
			static_assert(sizeof(Type) <= sizeof(Result));
			constexpr auto params = []() -> std::tuple<Result, Result> {
				if constexpr (sizeof(Result) == 4) {
					return {0x811c'9dc5, 0x100'0193};
				} else {
					static_assert(sizeof(Result) == 8);
					return {0xcbf2'9ce4'8422'2325, 0x100'0000'01b3};
				}
			}();
			constexpr auto offset_basis = std::get<0>(params);
			constexpr auto prime = std::get<1>(params);
			auto hash = offset_basis;
			for (auto value : data) {
				hash ^= static_cast<std::make_unsigned_t<Type>>(value);
				hash *= prime;
			}
			return hash;
		}

		template <class Char>
		constexpr auto operator()(std::basic_string_view<Char> view) const -> Result {
			return (*this)(std::span<const Char>{view.data(), view.size()});
		}
};

export auto fnv1a_hash32 = fnv1a_hash_of<std::uint32_t>{};
export auto fnv1a_hash64 = fnv1a_hash_of<std::uint64_t>{};

// constexpr `typeid(Type).hash_code()` replacement
export template <class Result, class Type>
consteval auto type_hash_of() -> Result {
#if __clang__
	constexpr auto name = std::string_view{std::source_location::current().function_name()};
	// auto util::type_hash_of() [Result = unsigned int, Type = int]
	// auto util::type_hash_of() [Result = unsigned int, Type = (lambda at /workspace/playground/sandbox.cc:15:12)]
	if (name.contains("lambda at ")) {
		throw std::logic_error{"cannot hash a lambda type"};
	}
#elif __GNUC__
	constexpr auto name = std::string_view{__PRETTY_FUNCTION__};
	// consteval auto util::type_hash_of@util() [with Result = unsigned int; Type = int]
	// consteval auto util::type_hash_of@util() [with Result = unsigned int; Type = main()::<lambda()>]
	if (name.contains("lambda(")) {
		throw std::logic_error{"cannot hash a lambda type"};
	}
#else
#error "Unsupported compiler"
#endif
	return fnv1a_hash_of<Result>{}(name);
}

export template <class Type>
constexpr auto type_hash32 = type_hash_of<std::uint32_t, Type>();

export template <class Type>
constexpr auto type_hash64 = type_hash_of<std::uint64_t, Type>();

static_assert(type_hash32<int> != type_hash32<unsigned>);

} // namespace util
