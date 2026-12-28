module;
#include <cassert>
export module v8_js:error;
import :accept;
import :recovery;
import auto_js;
import std;
import v8;

namespace js::iv8 {

// Transfer a v8 exception message into `js::error_value`, hopefully without throwing again.
auto externalize_caught_error(context_lock_witness lock, const v8::TryCatch& try_catch) -> js::error_value;

// Transfer an arbitrary v8 value into `js::error_value`. Probably the result of a promise.
auto externalize_caught_error(context_lock_witness lock, v8::Local<v8::Value> value) -> js::error_value;

// Select support for `recovery_frame`
template <class Lock>
struct uses_recovery_frame : std::false_type {};

template <class Agent>
	requires Agent::uses_recovery_frame
struct uses_recovery_frame<Agent> : std::true_type {};

template <class Agent, auto Revive, class... Implements>
struct uses_recovery_frame<context_lock_witness_of<Agent, Revive, Implements...>> : uses_recovery_frame<Agent> {};

// Catch `iv8::pending_error` or `js::error`, converting to thrown v8 runtime error.
export template <std::derived_from<context_lock_witness> Lock>
auto invoke_internal_error_scope(const Lock& lock, auto operation) {
	using result_type = decltype(operation());
	auto invoke = [ & ] -> auto {
		try {
			return operation();
		} catch (const iv8::pending_error& /*error*/) {
		} catch (const js::error& error) {
			auto exception = js::transfer_in_strict<v8::Local<v8::Value>>(error, lock);
			lock.isolate()->ThrowException(exception);
		}
		return result_type{};
	};
	if (uses_recovery_frame<std::remove_cvref_t<Lock>>::value) {
		return recovery_frame::stop(invoke);
	} else {
		return invoke();
	}
};

// Catch pending js errors and externalize them as `js::error_value`.
// `std::optional<std::expected<T, js::error_value>>` is returned. The outer optional is nullopt in
// the case of terminating execution.
export [[nodiscard]] auto invoke_externalized_error_scope(context_lock_witness lock, const auto& operation) {
	using result_type = decltype(operation());
	using value_type = std::optional<std::expected<result_type, js::error_value>>;
	const auto try_catch = v8::TryCatch{lock.isolate()};
	try {
		auto [... result ] = util::invoke_elide_pack(operation);
		return value_type{std::in_place, std::in_place, std::move(result)...};
	} catch (const iv8::pending_error& /*error*/) {
		assert(try_catch.HasCaught());
		if (lock.isolate()->IsExecutionTerminating()) {
			return value_type{std::nullopt};
		} else {
			return value_type{std::in_place, std::unexpect, externalize_caught_error(lock, try_catch)};
		}
	} catch (const js::error& error) {
		return value_type{std::in_place, std::unexpect, error};
	}
}

// Catch pending js errors as the thrown `v8::Local<v8::Value>`
[[nodiscard]] auto invoke_caught_error_scope(context_lock_witness lock, const auto& operation) {
	using result_type = decltype(operation());
	using value_type = std::expected<result_type, v8::Local<v8::Value>>;
	auto try_catch = v8::TryCatch{lock.isolate()};
	try {
		auto [... result ] = util::invoke_elide_pack(operation);
		return value_type{std::in_place, std::move(result)...};
	} catch (const iv8::pending_error& /*error*/) {
		assert(try_catch.HasCaught());
		if (!try_catch.CanContinue()) {
			try_catch.ReThrow();
			throw;
		} else {
			return value_type{std::unexpect, try_catch.Exception()};
		}
	} catch (const js::error& error) {
		return value_type{std::unexpect, js::transfer_in_strict<v8::Local<v8::Value>>(error, lock)};
	}
}

// Return `std::expected` from a single throwable v8 operation
export template <class Operation>
auto unmaybe_one(context_lock_witness lock, Operation operation) {
	constexpr auto maybe_local_type =
		[]<class Type>(std::type_identity<v8::MaybeLocal<Type>> /*tag*/) { return type<Type>; };
	using local_type = type_t<maybe_local_type(type<std::invoke_result_t<Operation>>)>;
	using value_type = std::expected<v8::Local<local_type>, js::error_value>;
	const auto try_catch = v8::TryCatch{lock.isolate()};
	auto maybe_value = v8::MaybeLocal<local_type>{operation()};
	auto value = v8::Local<local_type>{};
	if (maybe_value.ToLocal(&value)) {
		return value_type{std::in_place, value};
	} else {
		assert(try_catch.HasCaught());
		return value_type{std::unexpect, externalize_caught_error(lock, try_catch)};
	}
}

} // namespace js::iv8
