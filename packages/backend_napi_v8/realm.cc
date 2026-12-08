module backend_napi_v8;
import :environment;
import :lock;
import :module_;
import :reference;
import :snapshot;
import :utility;
import std;

namespace backend_napi_v8 {

realm_handle::realm_handle(agent_handle agent, js::iv8::shared_remote<v8::Context> realm) :
		agent_{std::move(agent)},
		realm_{std::move(realm)} {}

auto realm_handle::create(const environment::lock& lock, agent_handle& agent) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, agent_handle agent, js::iv8::shared_remote<v8::Context> realm) -> auto {
			return js::forward{class_template(lock)->construct(lock, std::move(agent), std::move(realm))};
		}
	);
	agent.schedule(
		[](
			const agent_handle::lock& lock,
			auto resolver,
			agent_handle agent
		) -> void {
			auto realm = make_shared_remote(lock, lock->make_context());
			resolver(std::move(agent), std::move(realm));
		},
		std::move(resolver),
		agent
	);
	return js::forward{promise};
}

auto realm_handle::acquire_global_object(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, reference_handle reference) -> auto {
			return js::forward{reference_handle::class_template(lock)->construct(lock, std::move(reference))};
		}
	);
	agent_.schedule(
		[](
			const agent_handle::lock& lock,
			auto resolver,
			agent_handle agent,
			js::iv8::shared_remote<v8::Context> realm_remote
		) -> void {
			auto realm_local = realm_remote->deref(lock);
			auto global = realm_local->Global();
			resolver(reference_handle{lock, std::move(agent), std::move(realm_remote), global});
		},
		std::move(resolver),
		agent_,
		realm_
	);
	return js::forward{promise};
}

auto realm_handle::create_capability(const environment::lock& lock, capability_interface_type capability_interface, create_capability_options options) -> forward_promise_type {
	return module_handle::create_capability(lock, *this, std::move(capability_interface), std::move(options));
}

auto realm_handle::release() -> void {
	[[maybe_unused]] auto agent = std::move(agent_);
	[[maybe_unused]] auto realm = std::move(realm_);
}

auto realm_handle::snapshot_modules(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock, snapshot_modules_result);
	agent_.schedule(
		[ realm = realm_ ](
			const agent_handle::lock& lock,
			auto resolver
		) -> void {
			auto records = context_scope_operation(lock, realm->deref(lock), [](const realm_scope& realm) -> auto {
				return claim_snapshot_module_records(realm);
			});
			if (records) {
				resolver(*std::move(records));
			} else {
				resolver.reject(std::move(records).error());
			}
		},
		std::move(resolver)
	);
	return js::forward{promise};
}

auto realm_handle::class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<realm_handle>> {
	return lock->class_template(
		std::type_identity<realm_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"Realm">},
			js::class_method{util::str<"acquireGlobalObject">, std::cw<&realm_handle::acquire_global_object>},
			js::class_method{util::str<"createCapability">, std::cw<&realm_handle::create_capability>},
			js::class_method{util::str<"release">, std::cw<&realm_handle::release>},
			js::class_method{util::str<"snapshotModules">, std::cw<&realm_handle::snapshot_modules>},
		}
	);
}

} // namespace backend_napi_v8
