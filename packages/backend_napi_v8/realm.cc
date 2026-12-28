module backend_napi_v8;
import :environment;
import :lock;
import :module_;
import :reference.host;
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
			std::views::transform([ & ](auto entry) -> capability_type {
				auto [ name, capability ] = std::move(entry);
				return {std::move(name), std::move(*capability).acquire(lock)};
			}),
	};
	agent.schedule(
		[](
			const agent_handle::lock& lock,
			auto resolver,
			agent_handle agent,
			std::vector<capability_type> capabilities
		) -> void {
			using expected_modules = std::expected<std::vector<named_module_type>, js::error_value>;
			auto context = lock->make_context();
			js::iv8::context_embedder_data_slot<>::allocate(lock, context_embedder_data_slots, context);
			auto modules = [ & ] -> expected_modules {
				auto realm_lock = js::iv8::context_managed_lock{lock, context};
				// Acquire snapshot modules
				auto snapshot = acquire_snapshot_modules(realm_lock).value_or(snapshot_modules_type{});
				auto modules = std::move(snapshot.modules);
				// Place capability binding slots
				auto bindings = capability_bindings{};
				auto sizes = capabilities | std::views::values | std::views::transform(&capability_handle::exports_type::size);
				bindings.reserve(std::ranges::fold_left(sizes, 0UZ, std::plus{}));
				// Snapshot modules are sorted, so sort capabilities object as well
				std::ranges::sort(capabilities, {}, &capability_type::first);
				auto non_snapshot_capabilities = std::vector<capability_type>{};
				auto capability = capabilities.begin();
				for (const auto& [ name, declared ] : snapshot.capabilities) {
					for (; capability != capabilities.end() && capability->first < name; ++capability) {
						non_snapshot_capabilities.push_back(std::move(*capability));
					}
					if (capability == capabilities.end() || capability->first != name) {
						return expected_modules{std::unexpect, js::type_error{u"Missing snapshot capability: '" + name + u"'"}};
					}
					// Sorted view by name
					auto& exports = capability++->second;
					auto sorted = std::vector{
						std::from_range,
						exports | std::views::transform([](auto& entry) -> auto { return std::ref(entry); })
					};
					constexpr auto key = &capability_handle::exports_type::value_type::first;
					std::ranges::sort(sorted, string_less, key);
					auto same_names = std::ranges::equal(sorted, declared, string_equal, key);
					if (!same_names) {
						return expected_modules{std::unexpect, js::type_error{u"Snapshot capability exports differ: '" + name + u"'"}};
					}
					for (auto entry : sorted) {
						bindings.push_binding(std::move(entry.get().second));
					}
				}
				non_snapshot_capabilities.append_range(std::ranges::subrange{capability, capabilities.end()} | std::views::as_rvalue);
				// Add the extra capability modules
				modules.reserve(modules.size() + non_snapshot_capabilities.size());
				auto bind = [ & ](capability_function_handle::binding_type function) -> v8::Local<v8::FunctionTemplate> {
					return bindings.push_make_binding(realm_lock, std::move(function));
				};
				for (auto& [ name, exports ] : non_snapshot_capabilities) {
					auto module_record = make_capability_module(realm_lock, name, std::move(exports), bind);
					modules.emplace_back(std::move(name), make_shared_remote(lock, module_record));
				}
				if (!bindings.empty()) {
					capability_bindings::install(lock, context, std::move(bindings));
				}
				return modules;
			}();
			if (modules) {
				resolver(std::move(agent), make_shared_remote(lock, context), *std::move(modules));
			} else {
				resolver.reject(std::move(modules).error());
			}
		},
		std::move(resolver),
		agent,
		std::move(capabilities)
	);
	return js::forward{promise};
}

auto realm_handle::acquire_modules(const environment::lock& lock) const {
	return named_modules_result(lock, agent_, modules_);
}

auto realm_handle::acquire_global_object(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, host_reference_handle reference) -> auto {
			return js::forward{host_reference_handle::class_template(lock)->construct(lock, std::move(reference))};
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
			resolver(host_reference_handle{std::move(agent), lock, {realm_local, global}});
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
