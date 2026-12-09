export module v8_js:callback;
export import :callback_storage;
import :callback_info;
import :error;
import :object;
import :wrappable;
import auto_js;
import std;
import util;
import v8;

namespace js::iv8 {

// Convert incoming template lock type into runtime context lock type.
template <class>
struct revive_lock_type : std::type_identity<context_lock_witness> {};

template <class Agent, auto Revive, class... Implements>
struct revive_lock_type<isolate_lock_witness_of<Agent, Revive, Implements...>>
		: std::type_identity<const context_lock_witness_of<Agent, Revive, Implements...>&> {};

template <class Agent, auto Revive, class... Implements>
struct revive_lock_type<context_lock_witness_of<Agent, Revive, Implements...>>
		: std::type_identity<const context_lock_witness_of<Agent, Revive, Implements...>&> {};

// Free function callback maker without noexcept
constexpr auto make_free_function_with_try_catch =
	[]<class Lock, class... Args, bool Nx, class Result>(
		std::type_identity<auto(Lock, Args...) noexcept(Nx)->Result> /*signature*/,
		auto callback
	) -> auto {
	using callback_type = decltype(callback);
	auto bound_function = util::bind{
		[](callback_type& callback, Lock lock, const v8::FunctionCallbackInfo<v8::Value>& info) noexcept(Nx) -> void {
			auto disallow_js =
				v8::Isolate::DisallowJavascriptExecutionScope{lock.isolate(), v8::Isolate::DisallowJavascriptExecutionScope::THROW_ON_FAILURE};
			invoke_internal_error_scope(lock, [ & ] -> void {
				auto run = [ & ] -> decltype(auto) {
					return std::apply(
						callback,
						std::tuple_cat(
							std::forward_as_tuple(lock),
							js::transfer_out<std::tuple<js::functional::parameter_transfer_as_t<Args>...>>(callback_info{info}, lock)
						)
					);
				};
				// A void callback leaves the return value alone: `undefined`, unless the callback set it
				if constexpr (std::is_void_v<decltype(run())>) {
					run();
				} else {
					return_into(lock, info.GetReturnValue(), run());
				}
			});
		},
		std::move(callback),
	};
	return std::tuple{std::move(bound_function), sizeof...(Args)};
};

// Free function callback maker which can skip try/catch if there are no params, and it is also
// marked as noexcept.
constexpr auto make_free_function_noexcept =
	[]<class Lock, class Result>(
		std::type_identity<auto(Lock) noexcept -> Result> /*signature*/,
		auto callback
	) -> auto {
	static_assert(false, "untested");
	using callback_type = decltype(callback);
	auto bound_function = util::bind{
		[](callback_type& callback, Lock lock, const v8::FunctionCallbackInfo<v8::Value>& /*info*/) noexcept -> void {
			auto disallow_js =
				v8::Isolate::DisallowJavascriptExecutionScope{lock.isolate(), v8::Isolate::DisallowJavascriptExecutionScope::CRASH_ON_FAILURE};
			return js::transfer_in_strict<v8::Local<v8::Value>>(util::invoke_regular(callback, lock).value_or(undefined{}), lock);
		},
		std::move(callback),
	};
	return std::tuple{std::move(bound_function), 0};
};

// Make callback for plain free function
template <class Lock>
constexpr auto make_free_function(auto function) {
	constexpr auto make = util::overloaded{make_free_function_with_try_catch, make_free_function_noexcept};
	using revived_lock_type = revive_lock_type<Lock>::type;
	auto callback = js::functional::thunk_free_function<revived_lock_type, context_lock_witness>(std::move(function));
	using signature_type = util::function_signature_t<decltype(callback)>;
	return make(std::type_identity<signature_type>{}, std::move(callback));
}

// Constructor callback maker. `this` is wrapped with the constructed instance.
constexpr auto make_constructor_function_with_try_catch =
	[]<class Type, class Lock, class... Args, bool Nx, class Result>(
		std::type_identity<Type> /*type*/,
		std::type_identity<auto(Lock, Args...) noexcept(Nx)->Result> /*signature*/,
		auto callback
	) -> auto {
	static_assert(std::constructible_from<Type, Result>);
	using callback_type = decltype(callback);
	auto bound_function = util::bind{
		[](callback_type& callback, Lock lock, const v8::FunctionCallbackInfo<v8::Value>& info) noexcept(Nx) -> void {
			auto disallow_js =
				v8::Isolate::DisallowJavascriptExecutionScope{lock.isolate(), v8::Isolate::DisallowJavascriptExecutionScope::THROW_ON_FAILURE};
			invoke_internal_error_scope(lock, [ & ] -> void {
				if (!info.IsConstructCall()) {
					throw js::type_error{u"Class constructor cannot be invoked without 'new'"};
				}
				auto instance = std::apply(
					callback,
					std::tuple_cat(
						std::forward_as_tuple(lock),
						js::transfer_out<std::tuple<js::functional::parameter_transfer_as_t<Args>...>>(callback_info{info}, lock)
					)
				);
				wrappable_of<Type>::wrap(util::slice(lock), info.This(), std::move(instance));
			});
		},
		std::move(callback),
	};
	return std::tuple{std::move(bound_function), sizeof...(Args)};
};

// Make callback for constructor invocations
template <class Lock, class Type>
constexpr auto make_constructor_function(auto constructor) {
	using revived_lock_type = revive_lock_type<Lock>::type;
	constexpr auto make = util::overloaded{
		[](std::nullptr_t /*constructor*/) -> auto {
			auto bound_function = [](revived_lock_type lock, const v8::FunctionCallbackInfo<v8::Value>& /*info*/) -> void {
				invoke_internal_error_scope(lock, [] -> void {
					throw js::type_error{u"Illegal constructor"};
				});
			};
			return std::tuple{bound_function, 0};
		},
		[](auto constructor) -> auto {
			auto callback = js::functional::thunk_free_function<revived_lock_type, context_lock_witness>(std::move(constructor));
			using signature_type = util::function_signature_t<decltype(callback)>;
			return make_constructor_function_with_try_catch(std::type_identity<Type>{}, std::type_identity<signature_type>{}, std::move(callback));
		},
	};
	return make(std::move(constructor));
}

// Normalizes an optional `this_object` parameter which follows the lock in a member function.
constexpr auto thunk_this_object = []<class Callback>(Callback callback) constexpr -> auto {
	constexpr auto make_with_this =
		[]<class That, class Lock, class... Args, bool Nx, class Result>(
			std::type_identity<auto(That, Lock, this_object, Args...) noexcept(Nx)->Result> /*signature*/,
			auto callback
		) -> auto {
		return std::move(callback);
	};
	constexpr auto make_without_this =
		[]<class That, class Lock, class... Args, bool Nx, class Result>(
			std::type_identity<auto(That, Lock, Args...) noexcept(Nx)->Result> /*signature*/,
			auto callback
		) -> auto {
		return util::bind{
			[](Callback& callback, That that, Lock lock, this_object /*self*/, Args... args) noexcept(Nx) -> Result {
				return callback(that, std::forward<Lock>(lock), std::forward<Args>(args)...);
			},
			std::move(callback),
		};
	};

	constexpr auto make = util::overloaded{make_with_this, make_without_this};
	return make(std::type_identity<util::function_signature_t<decltype(callback)>>{}, std::move(callback));
};

// Member function callback maker. `this` is unwrapped to the receiver instance, and also passed
// along as `this_object`.
// TODO: A `noexcept` method without parameters could skip the try/catch, like
// `make_free_function_noexcept`.
constexpr auto make_member_function_with_try_catch =
	[]<class Type, class That, class Lock, class... Args, bool Nx, class Result>(
		std::type_identity<Type> /*type*/,
		std::type_identity<auto(That, Lock, this_object, Args...) noexcept(Nx)->Result> /*signature*/,
		auto callback
	) -> auto {
	using callback_type = decltype(callback);
	auto bound_function = util::bind{
		[](callback_type& callback, Lock lock, const v8::FunctionCallbackInfo<v8::Value>& info) noexcept(Nx) -> void {
			auto disallow_js =
				v8::Isolate::DisallowJavascriptExecutionScope{lock.isolate(), v8::Isolate::DisallowJavascriptExecutionScope::THROW_ON_FAILURE};
			invoke_internal_error_scope(lock, [ & ] -> void {
				auto* that = wrappable_of<Type>::unwrap(util::slice(lock), info.This());
				if (that == nullptr) {
					throw js::type_error{u"Invalid object type"};
				}
				auto self = this_object{info.This()};
				auto run = [ & ] -> decltype(auto) {
					return std::apply(
						callback,
						std::tuple_cat(
							std::forward_as_tuple(*that, lock, self),
							js::transfer_out<std::tuple<js::functional::parameter_transfer_as_t<Args>...>>(callback_info{info}, lock)
						)
					);
				};
				// A void callback leaves the return value alone: `undefined`, unless the callback set it
				if constexpr (std::is_void_v<decltype(run())>) {
					run();
				} else {
					return_into(lock, info.GetReturnValue(), run());
				}
			});
		},
		std::move(callback),
	};
	return std::tuple{std::move(bound_function), sizeof...(Args)};
};

// Make callback for method invocations
template <class Lock, class Type>
constexpr auto make_member_function(auto method) {
	using revived_lock_type = revive_lock_type<Lock>::type;
	auto callback = thunk_this_object(js::functional::thunk_member_function<revived_lock_type, context_lock_witness>(std::move(method)));
	using signature_type = util::function_signature_t<decltype(callback)>;
	return make_member_function_with_try_catch(std::type_identity<Type>{}, std::type_identity<signature_type>{}, std::move(callback));
}

} // namespace js::iv8
