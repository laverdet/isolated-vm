export module napi_js:api.finalizer;
import nodejs;
import std;
import util;

namespace js::napi {

// Generic finalizer for basic `std::unique_ptr<T>`
template <class Env, class Type, class Deleter>
auto make_finalizer(std::type_identity<Env> /*type*/, std::unique_ptr<Type, Deleter> unique) {
	if constexpr (std::is_empty_v<Deleter>) {
		// Finalizer uses a default-constructed deleter
		auto finalize = [](Env /*env*/, void* data, void* /*hint*/) -> void {
			Deleter deleter{};
			deleter(static_cast<Type*>(data));
		};
		return std::tuple{finalize, nullptr, std::move(unique)};
	} else {
		static_assert(std::is_trivially_destructible_v<Deleter>);
		static_assert(sizeof(Deleter) == sizeof(void*));
		// Hint is the deleter object
		auto finalize = [](Env /*env*/, void* data, void* hint) -> void {
			std::bit_cast<Deleter>(hint)(static_cast<Type*>(data));
		};
		return std::tuple{finalize, std::bit_cast<void*>(unique.get_deleter()), std::move(unique)};
	}
}

// Generic finalizer for `std::shared_ptr<T>`
template <class Env, class Type>
auto make_finalizer(std::type_identity<Env> /*type*/, std::shared_ptr<Type> shared) {
	// The `shared_ptr` control block is passed as the finalizer hint
	using releasable_type = std::unique_ptr<void, util::function_constant<&util::destroy_shared_ptr_control_block>>;
	auto releasable = releasable_type{util::release_shared_ptr_control_block(std::move(shared))};
	auto finalize = [](Env /*env*/, void* /*data*/, void* hint) -> void {
		util::destroy_shared_ptr_control_block(hint);
	};
	return std::tuple{finalize, releasable.get(), std::move(releasable)};
}

// Apply a finalizer to the given smart pointer type
template <class Pointer, class Apply>
auto apply_finalizer(Pointer smart_ptr, Apply apply) {
	using element_type = Pointer::element_type;
	constexpr auto napi_env_type = [] consteval -> auto {
		if constexpr (std::invocable<Apply, element_type*, node_api_basic_finalize, void*>) {
			return type<node_api_basic_env>;
		} else {
			static_assert(std::invocable<Apply, element_type*, napi_finalize, void*>);
			return type<napi_env>;
		}
	}();
	auto* pointer = smart_ptr.get();
	auto [ finalize, hint, releasable ] = make_finalizer(napi_env_type, std::move(smart_ptr));
	auto result = util::invoke_regular(std::move(apply), pointer, finalize, hint);
	releasable.release();
	return *std::move(result);
}

} // namespace js::napi
