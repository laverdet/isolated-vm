module;
#include <cassert>
module backend_napi_v8;
import :capability;
import :environment;
import :lock;
import :reference;
import :utility;
import auto_js;
import napi_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {

// Similar to `std::promise` / `std::future` except an abandoned promise resolves `std::nullopt`.
class capability_function_handle::sync_binding::result {
	public:
		using value_type = std::expected<js::value_t, js::error_value>;
		class future;
		class promise;

		static auto make() -> std::tuple<promise, future>;

	private:
		util::lockable_with<std::optional<value_type>, {.interuptable = true, .notifiable = true}> state_;
};

// Host side
class capability_function_handle::sync_binding::result::promise : util::non_copyable {
	public:
		promise(const promise&) = delete;
		promise(promise&&) = default;
		~promise() {
			if (state_) {
				set_value(value_type{std::in_place, js::null{}});
			}
		}
		auto operator=(const promise&) -> promise& = delete;
		auto operator=(promise&&) noexcept -> promise& = default;

		// Settling more than once is UB
		auto set_value(value_type value) -> void {
			std::exchange(state_, nullptr)->state_.write_notify()->emplace(std::move(value));
		}

	private:
		friend class result;
		explicit promise(std::shared_ptr<result> state) : state_{std::move(state)} {}

		std::shared_ptr<result> state_;
};

// Isolate side
class capability_function_handle::sync_binding::result::future : util::non_copyable {
	public:
		// Blocks until the value is settled. The result is empty if `stop_token` is stopped first.
		auto get(util::inplace_stop_token stop_token) -> std::optional<value_type> {
			auto lock = state_->state_.write_waitable(&std::optional<value_type>::has_value);
			lock.wait(stop_token);
			return std::move(*lock);
		}

	private:
		friend class result;
		explicit future(std::shared_ptr<result> state) : state_{std::move(state)} {}

		std::shared_ptr<result> state_;
};

auto capability_function_handle::sync_binding::result::make() -> std::tuple<promise, future> {
	auto state = std::make_shared<result>();
	return {promise{state}, future{std::move(state)}};
}

// `capability_function_handle::abstract_binding`
capability_function_handle::abstract_binding::abstract_binding(capability_kind kind, const environment::lock& lock, js::napi::shared_remote<js::function_tag> callback) :
		scheduler_{lock->scheduler().make_ref(lock)},
		callback_{std::move(callback)},
		kind_{kind} {}

// `capability_function_handle::sync_binding`
auto capability_function_handle::sync_binding::invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> void {
	auto [ promise, future ] = sync_binding::result::make();
	scheduler()(
		// Invoked in the node thread. Invokes `callback(...params)` and settles `promise` through one
		// of the two functions.
		[](
			napi_env nenv,
			napi_value /*nothing*/,
			sync_binding::result::promise promise,
			const js::napi::remote<js::function_tag>& callback,
			js::values_vector_t params
		) -> void {
			auto& host_environment = napi::environment::unsafe_get_environment_as<environment>(nenv);
			auto lock = environment::lock{napi::environment_lock_witness::make_witness(host_environment), host_environment};
			// `resolve` & `reject` share ownership of the promise
			const auto shared = std::make_shared<sync_binding::result::promise>(std::move(promise));
			auto dispatched = napi::invoke_externalized_error_scope(lock, [ & ] -> void {
				auto resolve = js::free_function{
					[ shared ](const environment::lock& lock, js::forward<js::napi::local_of<>> value) -> void {
						shared->set_value(napi::invoke_externalized_error_scope(lock, [ & ] -> js::value_t {
							return transfer_from_host<js::value_t>(lock, *value);
						}));
					},
				};
				auto reject = js::free_function{
					[ shared ](const environment::lock& lock, js::forward<js::napi::local_of<>> reason) -> void {
						shared->set_value(std::unexpected{napi::externalize_caught_error(lock, *reason)});
					},
				};
				auto params_value = js::transfer_in_strict<js::napi::local_of<>>(std::move(params), lock, accept_references);
				auto [ resolve_value, reject_value ] = [ & ] -> auto {
					using transfer_type = std::array<js::napi::local_of<js::function_tag>, 2>;
					auto subject = [ & ] -> auto { return std::forward_as_tuple(std::move(resolve), std::move(reject)); };
					return js::transfer_in_strict<transfer_type>(subject(), lock);
				}();
				callback.deref(lock)->invoke_async(lock, params_value.cast(vector_tag{}), resolve_value, reject_value);
			});
			if (!dispatched) {
				shared->set_value(std::unexpected{std::move(dispatched).error()});
			}
		},
		std::move(promise),
		std::cref(*callback()),
		transfer_from_runtime<js::values_vector_t>(lock, arguments)
	);
	// Block until the host settles, or the agent is terminated.
	auto& scheduler = lock->storage()->foreground_runner().scheduler();
	auto value = scheduler.suspend([ & ] -> auto {
		auto suspension = js::iv8::isolated::executor::timeout::suspension{lock->executor()};
		auto unlock = js::iv8::isolated::executor::unlock{util::slice(lock), lock->executor()};
		return future.get(lock->executor().stop_token());
	});
	if (value) {
		if (*value) {
			// Resolved
			auto result = js::transfer_in_strict<v8::Local<v8::Value>>(**std::move(value), lock, accept_references);
			js::iv8::return_into(lock, arguments.return_value(), js::forward{result});
		} else {
			// Rejected
			lock.isolate()->ThrowException(js::transfer_in_strict<v8::Local<v8::Value>>(std::move(value)->error(), lock));
			throw js::iv8::pending_error{};
		}
	} else {
		// Abandoned
		js::iv8::return_into(lock, arguments.return_value(), js::null{});
	}
}

// `capability_function_handle::void_binding`
auto capability_function_handle::void_binding::invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> void {
	scheduler()(
		[](
			napi_env nenv,
			napi_value /*nothing*/,
			js::napi::shared_remote<js::function_tag> callback,
			js::values_vector_t params
		) -> void {
			auto& host_environment = napi::environment::unsafe_get_environment_as<environment>(nenv);
			auto lock = environment::lock{napi::environment_lock_witness::make_witness(host_environment), host_environment};
			napi::invoke_uncaught_error_scope(lock, [ & ] -> void {
				auto argv = js::transfer_in_strict<std::vector<napi_value>>(std::move(params), lock, accept_references);
				callback->deref(lock)->invoke(lock, argv);
			});
		},
		callback(),
		transfer_from_runtime<js::values_vector_t>(lock, arguments)
	);
}

// Basically the same thing in `promise.cc` but for the isolate side
class capability_function_handle::async_binding::result : util::non_moveable {
	public:
		using value_type = std::expected<js::value_t, js::error_value>;

		result(agent_handle agent, js::iv8::shared_remote<v8::Context> realm, js::iv8::shared_remote<v8::Promise::Resolver> resolver) :
				agent_{std::move(agent)},
				realm_{std::move(realm)},
				resolver_{std::move(resolver)} {}
		result(const result&) = delete;
		~result() {
			if (resolver_) {
				settle(value_type{std::in_place, js::null{}});
			}
		}
		auto operator=(const result&) -> result& = delete;

		// Settles the realm's promise in the agent. Settling more than once is UB.
		auto settle(value_type value) -> void {
			agent_.schedule(
				[](
					const agent_handle::lock& agent_lock,
					const js::iv8::shared_remote<v8::Context>& realm,
					js::iv8::shared_remote<v8::Promise::Resolver> resolver,
					value_type value
				) -> void {
					realm_scope_operation(agent_lock, realm, [ & ](const realm_scope& lock) -> void {
						// Reactions run in the microtask checkpoint which follows, and report their own errors
						std::ignore = invoke_completion_scope(lock, [ & ] -> void {
							js::iv8::recovery_frame::invoke([ & ] -> void {
								// The checkpoint is skipped unless JS is allowed
								auto allow_js = v8::Isolate::AllowJavascriptExecutionScope{lock.isolate()};
								auto local = resolver->deref(lock);
								if (value) {
									auto result = js::transfer_in_strict<v8::Local<v8::Value>>(*std::move(value), lock, accept_references);
									js::iv8::unmaybe(local->Resolve(lock.context(), result));
								} else {
									auto reason = js::transfer_in_strict<v8::Local<v8::Value>>(std::move(value).error(), lock);
									js::iv8::unmaybe(local->Reject(lock.context(), reason));
								}
							});
						});
					});
				},
				realm_,
				std::exchange(resolver_, nullptr),
				std::move(value)
			);
		}

	private:
		agent_handle agent_;
		js::iv8::shared_remote<v8::Context> realm_;
		js::iv8::shared_remote<v8::Promise::Resolver> resolver_;
};

// `capability_function_handle::async_binding`
auto capability_function_handle::async_binding::invoke(const realm_scope& lock, const js::iv8::callback_info& arguments) const -> void {
	auto params = transfer_from_runtime<js::values_vector_t>(lock, arguments);
	auto resolver = js::iv8::unmaybe(v8::Promise::Resolver::New(lock.context()));
	auto agent_resolver = std::make_shared<async_binding::result>(
		agent_handle{*lock},
		get_context_shared_remote(lock),
		js::iv8::make_shared_remote(lock, resolver)
	);
	scheduler()(
		[](
			napi_env nenv,
			napi_value /*nothing*/,
			const std::shared_ptr<async_binding::result>& agent_resolver,
			const js::napi::remote<js::function_tag>& callback,
			js::values_vector_t params
		) -> void {
			auto& host_environment = napi::environment::unsafe_get_environment_as<environment>(nenv);
			auto lock = environment::lock{napi::environment_lock_witness::make_witness(host_environment), host_environment};
			auto dispatched = napi::invoke_externalized_error_scope(lock, [ & ] -> void {
				// Construct `resolve` and `reject` which are passed to napi
				auto resolve = js::free_function{
					[ agent_resolver ](const environment::lock& lock, js::forward<js::napi::local_of<>> value) -> void {
						agent_resolver->settle(napi::invoke_externalized_error_scope(lock, [ & ] -> js::value_t {
							return transfer_from_host<js::value_t>(lock, *value);
						}));
					},
				};
				auto reject = js::free_function{
					[ agent_resolver ](const environment::lock& lock, js::forward<js::napi::local_of<>> reason) -> void {
						agent_resolver->settle(std::unexpected{napi::externalize_caught_error(lock, *reason)});
					},
				};
				auto params_value = js::transfer_in_strict<js::napi::local_of<>>(std::move(params), lock, accept_references);
				using resolver_type = std::array<js::napi::local_of<js::function_tag>, 2>;
				auto [ resolve_value, reject_value ] =
					js::transfer_in_strict<resolver_type>(std::forward_as_tuple(std::move(resolve), std::move(reject)), lock);
				callback.deref(lock)->invoke_async(lock, params_value.cast(vector_tag{}), resolve_value, reject_value);
			});
			if (!dispatched) {
				agent_resolver->settle(std::unexpected{std::move(dispatched).error()});
			}
		},
		std::move(agent_resolver),
		std::cref(*callback()),
		std::move(params)
	);
	js::iv8::return_into(lock, arguments.return_value(), js::forward{resolver->GetPromise()});
}

// `capability_function_handle::async_function`
auto capability_function_handle::async_function::bind(const environment::lock& lock) && -> binding_type {
	return binding_type{std::type_identity<async_binding>{}, lock, std::move(*this).callback()};
}

auto capability_function_handle::async(const environment::lock& lock, forward_callback_type callback) -> forward_function_type {
	auto function = function_type{std::type_identity<async_function>{}, js::napi::make_shared_remote(lock, *callback)};
	return js::forward{class_template(lock)->construct(lock, std::move(function))};
}

// `capability_function_handle::void_function`
auto capability_function_handle::void_function::bind(const environment::lock& lock) && -> binding_type {
	return binding_type{std::type_identity<void_binding>{}, lock, std::move(*this).callback()};
}

// `capability_function_handle::sync_function`
auto capability_function_handle::sync_function::bind(const environment::lock& lock) && -> binding_type {
	return binding_type{std::type_identity<sync_binding>{}, lock, std::move(*this).callback()};
}

// `capability_function_handle`
auto capability_function_handle::acquire() && -> function_type {
	if (!function_) {
		throw js::runtime_error{u"Capability function was already used"};
	}
	return *std::exchange(function_, std::nullopt);
}

auto capability_function_handle::sync(const environment::lock& lock, forward_callback_type callback) -> forward_function_type {
	auto function = function_type{std::type_identity<sync_function>{}, js::napi::make_shared_remote(lock, *callback)};
	return js::forward{class_template(lock)->construct(lock, std::move(function))};
}

auto capability_function_handle::void_(const environment::lock& lock, forward_callback_type callback) -> forward_function_type {
	auto function = function_type{std::type_identity<void_function>{}, js::napi::make_shared_remote(lock, *callback)};
	return js::forward{class_template(lock)->construct(lock, std::move(function))};
}

auto capability_function_handle::class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<capability_function_handle>> {
	return lock->class_template(
		std::type_identity<capability_function_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"CapabilityFunction">},
		}
	);
}

// `capability_handle`
capability_handle::capability_handle(interface_type capability_interface) {
	// The host functions are taken from their `CapabilityFunction` handles
	exports_.emplace(
		std::from_range,
		std::move(capability_interface) |
			std::views::transform([](auto pair) -> std::pair<js::string_t, capability_function_handle::function_type> {
				auto [ key, handle ] = std::move(pair);
				return {std::move(key), std::move(*handle).acquire()};
			})
	);
}

auto capability_handle::acquire(const environment::lock& lock) && -> exports_type {
	if (!exports_) {
		throw js::runtime_error{u"Capability was already used"};
	}
	return exports_type{
		std::from_range,
		*std::exchange(exports_, std::nullopt) |
			std::views::as_rvalue |
			std::views::transform([ & ](auto entry) -> std::pair<js::string_t, capability_function_handle::binding_type> {
				auto [ key, function ] = std::move(entry);
				return {std::move(key), std::move(*function).bind(lock)};
			}),
	};
}

auto capability_handle::shape() const -> shape_type {
	if (!exports_) {
		throw js::runtime_error{u"Capability was already used"};
	}
	return shape_type{
		std::from_range,
		*exports_ | std::views::transform([](const auto& entry) -> std::pair<js::string_t, capability_kind> {
			return {entry.first, entry.second->kind()};
		}),
	};
}

auto capability_handle::class_template(const environment::lock& lock) -> js::napi::local_of<js::class_tag_of<capability_handle>> {
	return lock->class_template(
		std::type_identity<capability_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"Capability">, &construct},
			js::class_static{util::str<"async">, &capability_function_handle::async},
			js::class_static{util::str<"sync">, &capability_function_handle::sync},
			js::class_static{util::str<"void">, &capability_function_handle::void_},
		}
	);
}

// `capability_bindings`
using capability_bindings_external = js::iv8::untagged_external<capability_bindings>;

// Trampoline callback data is the slot with the kind in the two bits above it. 30 bits in all, so
// it stays a Smi.
constexpr auto slot_bits = 28;
constexpr auto slot_mask = (std::int32_t{1} << slot_bits) - 1;

auto encode_trampoline_data(capability_kind kind, std::size_t slot) -> std::int32_t {
	assert(slot <= static_cast<std::size_t>(slot_mask));
	return static_cast<std::int32_t>(slot) | (std::int32_t{std::to_underlying(kind)} << slot_bits);
}

auto decode_trampoline_data(std::int32_t data) -> std::pair<capability_kind, std::size_t> {
	return {static_cast<capability_kind>(data >> slot_bits), static_cast<std::size_t>(data & slot_mask)};
}

auto capability_bindings::push_binding(capability_function_handle::binding_type binding) -> void {
	bindings_.push_back(std::move(binding));
}

auto capability_bindings::push_make_binding(
	const js::iv8::isolated::platform_isolate_lock& lock,
	capability_function_handle::binding_type binding
) -> v8::Local<v8::FunctionTemplate> {
	auto kind = binding->kind();
	bindings_.push_back(std::move(binding));
	return make_trampoline(lock, kind, bindings_.size() - 1);
}

auto capability_bindings::install(const agent_lock& lock, v8::Local<v8::Context> context, capability_bindings bindings) -> void {
	context->SetEmbedderDataV2(embedder_data_index, capability_bindings_external::make_collected(lock, std::move(bindings)));
}

auto capability_bindings::make_trampoline(const js::iv8::isolated::platform_isolate_lock& lock, capability_kind kind, std::size_t slot) -> v8::Local<v8::FunctionTemplate> {
	auto data = js::transfer_in_strict<v8::Local<v8::Primitive>>(encode_trampoline_data(kind, slot), lock);
	switch (kind) {
		case capability_kind::async:
			return js::iv8::isolated::make_stateless_function_template(lock, js::free_function{std::cw<&capability_trampoline<capability_function_handle::async_binding>>}, data);
		case capability_kind::sync:
			return js::iv8::isolated::make_stateless_function_template(lock, js::free_function{std::cw<&capability_trampoline<capability_function_handle::sync_binding>>}, data);
		case capability_kind::void_:
			return js::iv8::isolated::make_stateless_function_template(lock, js::free_function{std::cw<&capability_trampoline<capability_function_handle::void_binding>>}, data);

		default: std::unreachable();
	}
}

auto capability_bindings::binding(const realm_scope& lock, const js::iv8::callback_info& arguments) -> const capability_function_handle::binding_type& {
	// Nothing is bound in a context without the embedder data slot
	auto context = lock.context();
	if (context->GetNumberOfEmbedderDataFields() <= embedder_data_index) {
		throw js::runtime_error{u"Capability is not bound"};
	}
	auto external = context->GetEmbedderDataV2(embedder_data_index).As<v8::Value>();
	if (!external->IsExternal()) {
		throw js::runtime_error{u"Capability is not bound"};
	}
	const auto& bindings = *external.As<capability_bindings_external>()->value();
	auto [ kind, slot ] = decode_trampoline_data(js::transfer_out<std::int32_t>(arguments.data().As<v8::Value>(), lock));
	const auto& binding = bindings.bindings_.at(slot);
	// The slot was bound to another kind than the trampoline was declared with
	if (binding->kind() != kind) {
		throw js::type_error{u"Capability kind mismatch"};
	}
	return binding;
}

} // namespace backend_napi_v8
