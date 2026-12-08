module backend_napi_v8;
import :environment;
import :lock;
import :module_;
import :reference;
import :snapshot;
import :utility;
import std;

namespace backend_napi_v8 {

realm_handle::realm_handle(agent_handle agent, js::iv8::shared_remote<v8::Context> realm, std::vector<named_module_type> modules) :
		agent_{std::move(agent)},
		realm_{std::move(realm)},
		modules_{std::move(modules)} {}

auto realm_handle::create(const environment::lock& lock, agent_handle& agent, create_realm_options options) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(
		lock,
		[](
			const environment::lock& lock,
			agent_handle agent,
			js::iv8::shared_remote<v8::Context> realm,
			std::vector<named_module_type> modules
		) -> auto {
			return js::forward{class_template(lock)->construct(lock, std::move(agent), std::move(realm), std::move(modules))};
		}
	);
	// Acquire capability interfaces
	using capability_type = std::pair<std::u16string, capability_handle::exports_type>;
	auto capabilities = std::vector{
		std::from_range,
		std::move(options.capabilities).value_or(create_realm_options::capabilities_type{}) |
			std::views::as_rvalue |
			std::views::transform([](auto entry) -> capability_type {
				auto [ name, capability ] = std::move(entry);
				return {std::move(name), std::move(*capability).acquire()};
			}),
	};
	agent.schedule(
		[](
			const agent_handle::lock& lock,
			auto resolver,
			agent_handle agent,
			std::vector<capability_type> capabilities
		) -> void {
			auto context = lock->make_context();
			auto modules = context_scope_operation(lock, context, [ & ](const realm_scope& realm) -> std::vector<named_module_type> {
				// Acquire snapshot modules
				auto modules = acquire_snapshot_modules(realm).value_or(std::vector<named_module_type>{});
				modules.reserve(modules.size() + capabilities.size());
				// Add capability modules
				auto bindings = capability_bindings{};
				auto sync_count = std::size_t{};
				auto void_count = std::size_t{};
				for (const auto& exports : capabilities | std::views::values) {
					for (const auto& value : exports | std::views::values) {
						if (const auto* binding = std::get_if<capability_function_handle::binding_type>(&value)) {
							switch (binding->index()) {
								case 0: ++sync_count; break;
								case 1: ++void_count; break;
								default: std::unreachable();
							}
						}
					}
				}
				bindings.reserve(sync_count, void_count);
				for (auto& [ name, capability ] : capabilities) {
					auto exports = std::vector{
						std::from_range,
						capability |
							std::views::as_rvalue |
							std::views::transform([ & ](auto entry) -> auto {
								auto [ key, value ] = std::move(entry);
								auto value_template = std::visit(
									util::overloaded{
										[ & ](capability_function_handle::binding_type function) -> v8::Local<v8::Template> {
											return bindings.bind(realm, std::move(function));
										},
										[ & ](auto value) -> v8::Local<v8::Template> {
											return js::transfer_in<v8::Local<v8::Template>>(std::move(value), lock);
										},
									},
									std::move(value)
								);
								return std::pair{std::move(key), value_template};
							}),
					};
					auto module_record = js::iv8::module_record::create_synthetic(realm, name, std::move(exports));
					modules.emplace_back(std::move(name), make_shared_remote(lock, module_record));
				}
				if (!bindings.empty()) {
					capability_bindings::install(lock, context, std::move(bindings));
				}
				return modules;
			});
			resolver(std::move(agent), make_shared_remote(lock, context), std::move(modules));
		},
		std::move(resolver),
		agent,
		std::move(capabilities)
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

auto realm_handle::release() -> void {
	[[maybe_unused]] auto agent = std::move(agent_);
	realm_.reset();
	modules_.clear();
}

auto realm_handle::class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<realm_handle>> {
	return lock->class_template(
		std::type_identity<realm_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"Realm">},
			js::class_method{util::str<"acquireGlobalObject">, std::cw<&realm_handle::acquire_global_object>},
			js::class_method{util::str<"acquireModules">, std::cw<&realm_handle::acquire_modules>},
			js::class_method{util::str<"release">, std::cw<&realm_handle::release>},
		}
	);
}

} // namespace backend_napi_v8
