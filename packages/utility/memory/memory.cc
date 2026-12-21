export module util:memory;
export import :memory.autorelease_pool;
export import :memory.comparator;
export import :memory.header_array;
export import :memory.noinit_allocator;
import :platform.lockable;
import std;

namespace util {

// Deleter object for base class which does not have a virtual destructor
export template <class Type>
class derived_delete {
	public:
		template <std::derived_from<Type> As>
		explicit constexpr derived_delete(std::type_identity<As> /*type*/) noexcept :
				delete_{[](Type* pointer) noexcept -> void {
					delete static_cast<As*>(pointer);
				}} {}

		constexpr auto operator()(Type* value) const noexcept {
			delete_(value);
		}

	private:
		using function_type = auto(Type*) noexcept -> void;
		function_type* delete_;
};

export template <class Type, class Deleter>
auto move_pointer_operation(
	std::unique_ptr<Type, Deleter> unique,
	std::invocable<Type*, std::unique_ptr<Type, Deleter>> auto function
) -> decltype(auto) {
	auto* ptr = unique.get();
	return std::invoke(std::move(function), ptr, std::move(unique));
}

export template <class Type>
auto move_pointer_operation(
	std::shared_ptr<Type> shared,
	std::invocable<Type*, std::shared_ptr<Type>> auto function
) -> decltype(auto) {
	auto* ptr = shared.get();
	return std::invoke(std::move(function), ptr, std::move(shared));
}

export template <class To, std::derived_from<To> Type, class Deleter>
auto safe_pointer_upcast(std::unique_ptr<Type, Deleter> unique) {
	struct cast_deleter : Deleter {
			cast_deleter() = default;
			// NOLINTNEXTLINE(google-explicit-constructor)
			cast_deleter(Deleter deleter) noexcept : Deleter{std::move(deleter)} {}
			using Deleter::operator();
			constexpr auto operator()(To* ptr) const noexcept {
				(*this)(static_cast<Type*>(ptr));
			}
	};
	return std::unique_ptr<To, cast_deleter>{std::move(unique)};
}

// Aliasing constructor for `std::weak_ptr`. Basically the same as `std::shared_ptr{shared,
// any_pointer}`.
export template <class Type, class Owner>
auto alias_weak_ptr(std::weak_ptr<Owner> owner, Type* pointer) noexcept -> std::weak_ptr<Type> {
	using words_type = std::array<void*, 2>;
	static_assert(sizeof(std::weak_ptr<Owner>) == sizeof(words_type));
	auto& alias = reinterpret_cast<std::weak_ptr<Type>&>(owner);
	reinterpret_cast<words_type&>(alias).at(0) = pointer;
	return std::move(alias);
}

// Releases a `std::shared_ptr` control block as a `void*` which can be destroyed later with
// `destroy_shared_ptr_control_block`
export [[nodiscard]] auto release_shared_ptr_control_block(std::shared_ptr<void> shared) noexcept -> void* {
	// NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
	union storage {
			std::shared_ptr<void> leaked;
			~storage() {}
	};
	using words_type = std::array<void*, 2>;
	static_assert(sizeof(std::shared_ptr<void>) == sizeof(words_type));
	auto* control = reinterpret_cast<words_type&>(shared).at(1);
	std::ignore = storage{std::move(shared)};
	return control;
}

// Drops the reference held by a control block from `release_shared_ptr_control_block`
export auto destroy_shared_ptr_control_block(void* control) noexcept -> void {
	using words_type = std::array<void*, 2>;
	auto words = words_type{nullptr, control};
	std::destroy_at(&reinterpret_cast<std::shared_ptr<void>&>(words));
}

// Checks if two `std::shared_ptr` or `std::weak_ptr` share a control block, without locking either.
// Basically C++26 `owner_equal`.
export template <class Left, class Right>
	requires requires(const Left& left, const Right& right) { left.owner_before(right); }
auto same_control_block(const Left& left, const Right& right) noexcept -> bool {
	using words_type = std::array<void*, 2>;
	static_assert(sizeof(Left) == sizeof(words_type));
	static_assert(sizeof(Right) == sizeof(words_type));
	return reinterpret_cast<const words_type&>(left).at(1) == reinterpret_cast<const words_type&>(right).at(1);
}

// `std::atomic<std::shared_ptr<T>>` replacement when not available (macOS)
#if __cpp_lib_atomic_shared_ptr

export template <class Type>
using atomic_shared_ptr = std::atomic<std::shared_ptr<Type>>;

#else

export template <class Type>
class atomic_shared_ptr {
	public:
		auto load(auto /*order*/) const -> std::shared_ptr<Type> { return pointer_.read(); }
		auto store(auto value, auto /*order*/) -> void { *pointer_.write() = std::move(value); }

	private:
		util::lockable<std::shared_ptr<Type>> pointer_;
};

#endif

} // namespace util
