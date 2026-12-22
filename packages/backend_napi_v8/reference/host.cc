module backend_napi_v8;
import :transfer;

namespace backend_napi_v8 {

host_reference_handle::host_reference_handle(agent_handle agent, const js::iv8::remote_handle_lock& lock, locals locals) :
		host_reference_handle{[ & ] -> host_reference_handle {
			const auto type_of = js::iv8::typeof_of(lock.witness(), locals.value);
			switch (type_of) {
				case js::typeof_kind::null:
					return host_reference_handle{js::null_tag{}};
				case js::typeof_kind::undefined:
					return host_reference_handle{js::undefined_tag{}};
				default:
					return host_reference_handle{
						std::move(agent),
						type_of,
						js::iv8::make_shared_remote(lock, locals.realm),
						js::iv8::make_shared_remote(lock, locals.value),
					};
			}
		}()} {}

auto host_reference_handle::check_agent(const realm_scope& lock) const -> void {
	if (agent_ && agent_ != *lock) {
		throw js::runtime_error{u"Reference belongs to a different agent"};
	}
}

auto host_reference_handle::copy(const environment::lock& lock) -> forward_promise_type {
	switch (typeof_) {
		case js::typeof_kind::null:
			return js::forward{make_settled_promise(lock, js::null{})};
		case js::typeof_kind::undefined:
			return js::forward{make_settled_promise(lock, js::undefined{})};
		default:
			break;
	}

	// Fast path: try to immediately lock the agent isolate and transfer directly on the nodejs
	// thread
	auto maybe_transferred = agent_.try_lock([ & ](const agent_handle::lock& agent_lock) -> auto {
		auto realm_lock = js::iv8::context_managed_lock{agent_lock, realm_->deref(agent_lock)};
		return invoke_completion_scope(realm_lock, [ & ] -> js::forward<napi_value> {
			return js::forward{transfer_agent_to_host(lock, realm_lock, value_->deref(realm_lock))};
		});
	});
	if (maybe_transferred) {
		if (auto& transferred = *maybe_transferred) {
			return js::forward{make_settled_promise(lock, *std::move(transferred))};
		} else {
			// Terminated
			return js::forward{make_settled_promise(lock, js::null{})};
		}
	} else if (!maybe_transferred.error()) {
		// Agent is gone
		return js::forward{make_settled_promise(lock, js::null{})};
	}

	// Slow path: the isolate is busy, so dispatch from the scheduler
	auto [ promise, resolver ] = make_promise(lock, resolve_with_host_objects);
	agent_.schedule(
		[ value = value_,
			realm = realm_ ](
			const agent_handle::lock& lock,
			auto resolver
		) -> void {
			auto realm_lock = js::iv8::context_managed_lock{lock, realm->deref(lock)};
			auto maybe_transferred = invoke_completion_scope(realm_lock, [ & ] -> js::value_t {
				return transfer_from_agent<js::value_t>(realm_lock, value->deref(realm_lock));
			});
			if (maybe_transferred) {
				auto& transferred = *maybe_transferred;
				if (transferred) {
					resolver(*std::move(transferred));
				} else {
					resolver.reject(std::move(transferred).error());
				}
			}
		},
		std::move(resolver)
	);
	return js::forward{promise};
}

auto host_reference_handle::get(const environment::lock& lock, js::string_t name) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock, [](const environment::lock& lock, host_reference_handle reference) -> auto {
		return js::forward{host_reference_handle::class_template(lock)->construct(lock, std::move(reference))};
	});
	switch (typeof_) {
		// Any property on these types is just `undefined`
		case js::typeof_kind::bigint:
		case js::typeof_kind::boolean:
		case js::typeof_kind::number:
		case js::typeof_kind::string:
		case js::typeof_kind::symbol:
			resolver(host_reference_handle{js::undefined_tag{}});
			break;

		// `null` & `undefined` throw
		case js::typeof_kind::undefined:
			resolver.reject(js::error_value{js::type_error{u"Cannot read properties of undefined"}});
			break;
		case js::typeof_kind::null:
			resolver.reject(js::error_value{js::type_error{u"Cannot read properties of null"}});
			break;

		// `get` only does something on these object types
		case js::typeof_kind::object:
		case js::typeof_kind::function:
			agent_.schedule(
				[ value = value_ ](
					const agent_handle::lock& agent_lock,
					auto resolver,
					js::string_t name,
					agent_handle agent,
					js::iv8::shared_remote<v8::Context> realm
				) -> void {
					auto name_local = js::transfer_in_strict<v8::Local<v8::String>>(std::move(name), agent_lock);
					auto realm_lock = js::iv8::context_managed_lock{agent_lock, realm->deref(agent_lock)};
					auto local = value->deref(realm_lock).As<v8::Object>();
					auto maybe_reference = invoke_completion_scope(realm_lock, [ & ] -> host_reference_handle {
						if (js::iv8::unmaybe(local->HasRealNamedProperty(realm_lock.context(), name_local))) {
							auto property = js::iv8::unmaybe(local->GetRealNamedProperty(realm_lock.context(), name_local));
							return host_reference_handle{std::move(agent), agent_lock, {realm_lock.context(), property}};
						} else {
							return host_reference_handle{js::undefined_tag{}};
						}
					});
					if (maybe_reference) {
						auto& reference = *maybe_reference;
						if (reference) {
							resolver(*std::move(reference));
						} else {
							resolver.reject(std::move(reference).error());
						}
					}
				},
				std::move(resolver),
				std::move(name),
				agent_,
				realm_
			);
			break;
	}

	return js::forward{promise};
}

auto host_reference_handle::set(const environment::lock& lock, js::string_t name, js::forward<js::napi::local_of<>> value_local) -> forward_promise_type {
	auto value = transfer_from_host<js::value_t>(lock, *value_local);
	auto [ promise, resolver ] = make_promise(lock);
	switch (typeof_) {
		// Setting any property on these types is a no-op
		case js::typeof_kind::bigint:
		case js::typeof_kind::boolean:
		case js::typeof_kind::number:
		case js::typeof_kind::string:
		case js::typeof_kind::symbol:
			resolver.resolve(true);
			break;

		// `null` & `undefined` throw
		case js::typeof_kind::undefined:
			resolver.reject(js::error_value{js::type_error{u"Cannot set properties of undefined"}});
			break;
		case js::typeof_kind::null:
			resolver.reject(js::error_value{js::type_error{u"Cannot set properties of null"}});
			break;

		// `set` only does something on these object types
		case js::typeof_kind::object:
		case js::typeof_kind::function:
			agent_.schedule(
				[ receiver = value_, realm = realm_ ](
					const agent_handle::lock& agent_lock,
					auto resolver,
					js::string_t name,
					js::value_t value
				) -> void {
					auto name_local = js::transfer_in_strict<v8::Local<v8::String>>(std::move(name), agent_lock);
					auto realm_lock = js::iv8::context_managed_lock{agent_lock, realm->deref(agent_lock)};
					auto maybe_result = invoke_completion_scope(realm_lock, [ & ] -> bool {
						auto local = receiver->deref(realm_lock).As<v8::Object>();
						return iv8::recovery_frame::invoke([ & ] -> auto {
							// Delete key before transferring in, potentially freeing up some v8 heap
							js::iv8::unmaybe(local->Delete(realm_lock.context(), name_local));
							auto transferred = js::transfer_in_strict<v8::Local<v8::Value>>(std::move(value), realm_lock, accept_host_objects);
							return js::iv8::unmaybe(local->CreateDataProperty(realm_lock.context(), name_local, transferred));
						});
					});
					if (maybe_result) {
						auto& result = *maybe_result;
						if (result) {
							resolver.resolve(*result);
						} else {
							resolver.reject(std::move(result).error());
						}
					}
				},
				std::move(resolver),
				std::move(name),
				std::move(value)
			);
			break;
	}

	return js::forward{promise};
}

auto host_reference_handle::invoke(const environment::lock& lock, js::forward<js::napi::local_of<list_tag>> params_local, invoke_options options) -> forward_promise_type {
	auto params = transfer_from_host<js::values_vector_t>(lock, *params_local, options.transfer.value_or(js::napi::value_of<js::list_tag>{}));
	auto [ promise, resolver ] = make_promise(lock, resolve_with_host_objects);
	if (typeof_ == js::typeof_kind::function) {
		agent_.schedule(
			[ value = value_,
				realm = realm_,
				timeout = options.timeout ](
				const agent_handle::lock& agent_lock,
				auto resolver,
				js::values_vector_t params
			) -> void {
				auto realm_lock = js::iv8::context_managed_lock{agent_lock, realm->deref(agent_lock)};
				auto zone = zone_frame{realm_lock, timeout};
				iv8::recovery_frame::invoke([ & ] -> void {
					auto maybe_result = invoke_completion_scope(realm_lock, [ & ] -> js::value_t {
						auto fn = value->deref(realm_lock).As<iv8::Function>();
						auto argv = js::transfer_in_strict<std::vector<v8::Local<v8::Value>>>(std::move(params), realm_lock, accept_host_objects);
						auto result = fn->invoke(realm_lock, std::span{argv});
						if (auto* record = transfer_record::match(result)) {
							return transfer_from_agent<js::value_t>(realm_lock, record->subject(realm_lock), record->transfer(realm_lock));
						} else {
							return transfer_from_agent<js::value_t>(realm_lock, result);
						}
					});
					if (maybe_result) {
						resolver(make_completion_record(std::move(*maybe_result)));
						perform_microtask_checkpoint(realm_lock);
					}
				});
			},
			std::move(resolver),
			std::move(params)
		);
	} else {
		resolver.reject(js::error_value{js::type_error{u"Reference is not a function"}});
	}
	return js::forward{promise};
}

auto host_reference_handle::class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<host_reference_handle>> {
	return lock->class_template(
		std::type_identity<host_reference_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"Reference">},
			js::class_method{util::str<"copy">, std::cw<&host_reference_handle::copy>},
			js::class_method{util::str<"get">, std::cw<&host_reference_handle::get>},
			js::class_method{util::str<"set">, std::cw<&host_reference_handle::set>},
			js::class_method{util::str<"invoke">, std::cw<&host_reference_handle::invoke>},
		}
	);
}

} // namespace backend_napi_v8
