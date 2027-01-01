export module util:utility.any;
import :type_traits.type_tag;
import :utility.cast;
import std;

namespace util {

class any_control {
	public:
		template <class Type>
		class of;

		using storage_type = std::array<std::intptr_t, 3>;
		using copy_signature = auto(const storage_type& storage) -> storage_type;
		using destroy_signature = auto(storage_type& storage) noexcept -> void;
		using move_signature = auto(storage_type& storage) noexcept -> storage_type;

		explicit constexpr any_control(util::type_tag tag, copy_signature* copy, move_signature* move, destroy_signature* destroy) :
				type_{tag}, copy_{copy}, move_{move}, destroy_{destroy} {}

		[[nodiscard]] constexpr auto copy(const storage_type& storage) const -> storage_type { return copy_(storage); }
		[[nodiscard]] constexpr auto type() const -> util::type_tag { return type_; }
		constexpr auto destroy(storage_type& storage) const noexcept -> void { destroy_(storage); }
		constexpr auto move(storage_type& storage) const noexcept -> storage_type { return move_(storage); }

	private:
		util::type_tag type_;
		copy_signature* copy_;
		move_signature* move_;
		destroy_signature* destroy_;
};

// Allocated `any`
template <class Type>
class any_control::of : public any_control {
	public:
		explicit constexpr of() : any_control{util::type_tag::of<Type>(), copy, move, destroy} {}

		static auto construct(auto&&... args) -> storage_type {
			auto result = std::make_unique<Type>(std::forward<decltype(args)>(args)...);
			return storage_type{reinterpret_cast<std::intptr_t>(result.release())};
		}

		static auto dereference(const storage_type& storage) noexcept -> const Type& { return *reinterpret_cast<const Type*>(storage.at(0)); }
		static auto dereference(storage_type& storage) noexcept -> Type& { return *reinterpret_cast<Type*>(storage.at(0)); }
		// NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
		static auto dereference(storage_type&& storage) noexcept -> Type&& { return std::move(dereference(storage)); }

	private:
		static auto copy(const storage_type& storage) -> storage_type { return construct(dereference(storage)); }
		static auto move(storage_type& storage) noexcept -> storage_type { return storage; }
		static auto destroy(storage_type& storage) noexcept -> void { std::unique_ptr<Type>{&dereference(storage)}; };
};

// Moved-from `any`
template <>
class any_control::of<void> : public any_control {
	public:
		explicit constexpr of() : any_control{util::type_tag::of<void>(), copy, move, destroy} {}

	private:
		constexpr static auto copy(const storage_type& /*storage*/) -> storage_type {
			storage_type result;
			return result;
		}

		constexpr static auto move(storage_type& /*storage*/) noexcept -> storage_type {
			storage_type result;
			return result;
		}

		constexpr static auto destroy(storage_type& /*storage*/) noexcept -> void {}
};

// Constexpr trivially copyable small `any`
template <class Type>
	requires(
		std::is_trivially_copyable_v<Type> &&
		(std::alignment_of_v<Type> <= std::alignment_of_v<any_control::storage_type>) &&
		(sizeof(Type) <= sizeof(any_control::storage_type))
	)
class any_control::of<Type> : public any_control {
	public:
		explicit constexpr of() : any_control{util::type_tag::of<Type>(), copy, move, destroy} {}

		constexpr static auto construct(auto&&... args) -> storage_type {
			auto result = Type{std::forward<decltype(args)>(args)...};
			return util::bit_padding_cast<storage_type>(result);
		}

		constexpr static auto dereference(const storage_type& storage) noexcept -> Type { return util::bit_truncation_cast<Type>(storage); }

	private:
		constexpr static auto copy(const storage_type& storage) -> storage_type { return storage; }
		constexpr static auto move(storage_type& storage) noexcept -> storage_type { return storage; }
		constexpr static auto destroy(storage_type& /*storage*/) noexcept -> void {}
};

// Small `any` (non-trivial, non-constexpr)
template <class Type>
	requires(
		(!std::is_trivially_copyable_v<Type>) &&
		(std::alignment_of_v<Type> <= std::alignment_of_v<any_control::storage_type>) &&
		(sizeof(Type) <= sizeof(any_control::storage_type))
	)
class any_control::of<Type> : public any_control {
	public:
		explicit constexpr of() : any_control{util::type_tag::of<Type>(), copy, move, destroy} {}

		static auto construct(auto&&... args) -> storage_type {
			storage_type result;
			std::construct_at(std::addressof(dereference(result)), std::forward<decltype(args)>(args)...);
			return result;
		}

		static auto dereference(const storage_type& storage) noexcept -> const Type& { return *reinterpret_cast<const Type*>(storage.data()); }
		static auto dereference(storage_type& storage) noexcept -> Type& { return *reinterpret_cast<Type*>(storage.data()); }
		// NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
		static auto dereference(storage_type&& storage) noexcept -> Type&& { return std::move(dereference(storage)); }

	private:
		static auto copy(const storage_type& storage) -> storage_type { return construct(dereference(storage)); }

		static auto move(storage_type& storage) noexcept -> storage_type {
			auto result = construct(std::move(dereference(storage)));
			destroy(storage);
			return result;
		}

		static auto destroy(storage_type& storage) noexcept -> void { std::destroy_at(std::addressof(dereference(storage))); }
};

// `std::any`-like class which guarantees 3 pointers of storage, and constexpr operations on small
// trivial types.
export class any {
	public:
		constexpr any() : storage_{}, control_{&control<void>} {}

		template <class Type>
		explicit constexpr any(std::in_place_type_t<Type> /*tag*/, auto&&... args) :
				storage_{any_control::of<Type>::construct(std::forward<decltype(args)>(args)...)},
				control_{&control<Type>} {}

		constexpr any(const any& other) :
				storage_{other.control_->copy(other.storage_)},
				control_{other.control_} {}

		constexpr any(any&& other) noexcept :
				storage_{other.control_->move(other.storage_)},
				control_{std::exchange(other.control_, &control<void>)} {}

		constexpr auto operator=(const any& other) -> any& {
			if (this != &other) {
				control_->destroy(storage_);
				storage_ = other.control_->copy(other.storage_);
				control_ = other.control_;
			}
			return *this;
		}

		constexpr auto operator=(any&& other) noexcept -> any& {
			if (this != &other) {
				control_->destroy(storage_);
				storage_ = other.control_->move(other.storage_);
				control_ = std::exchange(other.control_, &control<void>);
			}
			return *this;
		}

		constexpr ~any() { control_->destroy(storage_); }

		// Casting to the wrong type is UB
		template <class Type>
		constexpr auto cast(this auto&& self) noexcept -> decltype(auto) {
			static_assert(std::same_as<Type, std::remove_cvref_t<Type>>);
			return any_control::of<Type>::dereference(std::forward<decltype(self)>(self).storage_);
		}

		[[nodiscard]] constexpr auto type() const -> util::type_tag { return control_->type(); }

	private:
		template <class Type>
		constexpr static auto control = any_control::of<Type>{};

		any_control::storage_type storage_;
		const any_control* control_;
};

} // namespace util
