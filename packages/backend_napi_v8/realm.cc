module backend_napi_v8;
import :environment;
import :lock;
import :module_;
import :reference;
import :utility;
import std;

namespace backend_napi_v8 {

// `[ specifier, module ]`
using snapshot_module_type = std::tuple<std::u16string, js::iv8::shared_remote<js::iv8::module_record>>;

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

auto realm_handle::instantiate_runtime(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, js::iv8::shared_remote<js::iv8::module_record> module_record) -> auto {
			return js::forward{module_handle::class_template(lock)->construct(lock, std::move(module_record))};
		}
	);
	agent_.schedule(
		[ realm = realm_ ](
			const agent_handle::lock& lock,
			auto resolver
		) -> void {
			auto module_record = context_scope_operation(lock, realm->deref(lock), [ & ](const realm_scope& realm) -> auto {
				return make_shared_remote(lock, lock->environment().instantiate_runtime(realm));
			});
			resolver(module_record);
		},
		std::move(resolver)
	);
	return js::forward{promise};
}

auto realm_handle::snapshot_modules(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, std::vector<snapshot_module_type> records) -> auto {
			return js::tagged_range_of{
				js::vector_tag{},
				std::views::as_rvalue(std::move(records)) |
					std::views::transform([ &lock ](snapshot_module_type record) -> auto {
						auto [ specifier, module ] = std::move(record);
						auto module_value = js::forward{module_handle::class_template(lock)->construct(lock, std::move(module), specifier)};
						return std::tuple{std::move(specifier), module_value};
					}),
			};
		}
	);
	agent_.schedule(
		[ realm = realm_ ](
			const agent_handle::lock& lock,
			auto resolver
		) -> void {
			using expected_type = std::expected<std::vector<snapshot_module_type>, js::error_value>;
			auto records = context_scope_operation(lock, realm->deref(lock), [ & ](const realm_scope& realm) -> expected_type {
				auto context = realm.context();
				auto header = v8::Local<v8::Integer>{};
				if (!context->GetDataFromSnapshotOnce<v8::Integer>(0).ToLocal(&header)) {
					return std::unexpected{js::error_value{js::runtime_error{u"Snapshot modules are not available"}}};
				}
				auto count = static_cast<std::size_t>(header->Value());
				return std::vector{
					std::from_range,
					std::views::iota(0UZ, count) |
						std::views::transform([ & ](std::size_t index) -> snapshot_module_type {
							auto module_record = js::iv8::unmaybe(context->GetDataFromSnapshotOnce<v8::Module>(1 + (index * 2)));
							auto specifier = js::iv8::unmaybe(context->GetDataFromSnapshotOnce<v8::String>(2 + (index * 2)));
							return {
								js::transfer_out_strict<std::u16string>(specifier, realm),
								make_shared_remote(lock, module_record.As<js::iv8::module_record>()),
							};
						}),
				};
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
			js::class_constructor{util::cw<"Realm">},
			js::class_method{util::cw<"acquireGlobalObject">, util::fn<&realm_handle::acquire_global_object>},
			js::class_method{util::cw<"createCapability">, util::fn<&realm_handle::create_capability>},
			js::class_method{util::cw<"instantiateRuntime">, util::fn<&realm_handle::instantiate_runtime>},
			js::class_method{util::cw<"snapshotModules">, util::fn<&realm_handle::snapshot_modules>},
		}
	);
}

} // namespace backend_napi_v8
