module backend_napi_v8;
import :agent;
import :environment;
import :module_;
import :native_module;
import :runtime;
import :snapshot;
import :utility;
import std;

namespace backend_napi_v8 {
using js::iv8::isolated::snapshot_agent_storage;
using js::iv8::isolated::snapshot_blob;

// The storage, which is released by `createSnapshot` and `disposeAsync`
auto open(const std::shared_ptr<snapshot_agent_storage>& storage) -> snapshot_agent_storage& {
	if (!storage) {
		throw js::runtime_error{u"Snapshot creator is closed"};
	}
	return *storage;
}

// Declares a capability module in a snapshot creator from its shape
auto declare_capability(
	const js::iv8::isolated::platform_isolate_lock& lock,
	std::size_t& next_slot,
	std::u16string_view name,
	capability_handle::shape_type shape
) -> std::pair<v8::Local<js::iv8::module_record>, capability_interface_shape> {
	std::ranges::sort(shape, string_less, &capability_handle::shape_type::value_type::first);
	auto recorded = capability_interface_shape{std::from_range, shape | std::views::keys};
	auto bind = [ & ](capability_kind kind) -> v8::Local<v8::FunctionTemplate> {
		return capability_bindings::make_trampoline(lock, kind, next_slot++);
	};
	auto module = make_capability_module(lock, name, std::move(shape), bind);
	return {module, std::move(recorded)};
}

// snapshot_handle_value
snapshot_handle_value::snapshot_handle_value(
	std::shared_ptr<js::iv8::isolated::snapshot_agent_storage> snapshot,
	std::vector<capability_type> capabilities,
	std::vector<named_module_type> native_modules
) :
		storage_{std::move(snapshot)},
		capabilities_{std::move(capabilities)},
		native_modules_{std::move(native_modules)} {}

snapshot_handle_value::~snapshot_handle_value() {
	if (storage_) {
		storage_->close();
	}
}

auto snapshot_handle_value::create(const environment::lock& lock, create_snapshot_creator_options options) -> forward_promise_type {
	// A warmup snapshot will inherit references from the cold snapshot
	if (options.snapshot && (options.capabilities || options.native_modules)) {
		throw js::type_error{u"Capabilities and native modules cannot be declared in a warm snapshot"};
	}
	auto& maybe_native_modules = options.snapshot ? options.snapshot->native_modules : options.native_modules;
	auto& native_modules = maybe_native_modules ? *maybe_native_modules : maybe_native_modules.emplace();
	auto references = options.snapshot
		? options.snapshot->external_references()
		: snapshot_external_references(native_modules);
	auto cold_blob = std::move(options.snapshot).transform([ & ](snapshot_options&& snapshot) -> auto {
		return std::move(snapshot).acquire_blob(references);
	});

	// Collect native module interfaces
	constexpr auto select_interface = [](const auto& module) -> auto& { return module->interface(); };
	auto native_interfaces = std::vector{std::from_range, native_modules | std::views::transform(select_interface)};

	// Collect capability shapes, sorted by origin
	using named_shape_type = std::pair<std::u16string, capability_handle::shape_type>;
	auto& capability_dict = options.capabilities ? *options.capabilities : options.capabilities.emplace();
	auto shapes = std::vector{
		std::from_range,
		capability_dict |
			std::views::as_rvalue |
			std::views::transform([](auto entry) -> named_shape_type {
				auto [ name, capability ] = std::move(entry);
				return {std::move(name), capability->shape()};
			}),
	};
	std::ranges::sort(shapes, {}, &named_shape_type::first);

	auto [ promise, resolver ] = make_promise(
		lock,
		[](
			const environment::lock& lock,
			std::shared_ptr<snapshot_agent_storage> snapshot,
			std::vector<capability_type> capabilities,
			std::vector<named_module_type> native_modules
		) -> auto {
			return js::forward{class_template(lock)->construct(lock, std::move(snapshot), std::move(capabilities), std::move(native_modules))};
		}
	);
	lock->cluster().make_snapshot_agent(
		std::move(references),
		std::move(cold_blob),
		[ resolver = std::move(resolver),
			shapes = std::move(shapes),
			native_interfaces = std::move(native_interfaces) ](
			std::shared_ptr<snapshot_agent_storage> snapshot
		) mutable -> void {
			auto& storage = *snapshot;
			storage.schedule(
				[](
					const snapshot_agent_storage::lock& lock,
					auto resolver,
					std::shared_ptr<snapshot_agent_storage> snapshot,
					std::vector<named_shape_type> shapes,
					std::vector<native_module_interface> native_interfaces
				) -> void {
					js::iv8::context_embedder_data_slot<>::allocate(lock, context_embedder_data_slots, lock->scratch_context());
					// Instantiate native modules in the context
					auto native_modules = std::vector{
						std::from_range,
						native_interfaces | std::views::transform([ & ](const native_module_interface& interface) -> named_module_type {
							return {interface.origin, make_shared_remote(lock, interface.instantiate(lock))};
						}),
					};
					// Declare the capability modules, slotted in order, and record their shapes
					auto next_slot = std::size_t{};
					auto platform_lock = js::iv8::isolated::platform_isolate_lock{lock, *lock};
					auto context_lock = js::iv8::context_managed_lock{lock, lock->scratch_context()};
					auto capabilities = std::vector{
						std::from_range,
						shapes | std::views::as_rvalue | std::views::transform([ & ](named_shape_type entry) -> capability_type {
							auto [ name, shape ] = std::move(entry);
							auto [ module, recorded ] = declare_capability(platform_lock, next_slot, name, std::move(shape));
							auto shape_value = js::transfer_in_strict<v8::Local<v8::Value>>(std::move(recorded), context_lock);
							return {
								.name = std::move(name),
								.module = make_shared_remote(lock, module),
								.shape = make_unique_remote(lock, shape_value),
							};
						}),
					};
					resolver(std::move(snapshot), std::move(capabilities), std::move(native_modules));
				},
				std::move(resolver),
				std::move(snapshot),
				std::move(shapes),
				std::move(native_interfaces)
			);
		}
	);
	return js::forward{promise};
}

auto snapshot_handle_value::compile_module(const environment::lock& lock, js::string_t source_text, compile_module_options options) -> forward_promise_type {
	return host_module_handle::compile(lock, open(storage_), agent_handle{nullptr}, std::move(source_text), std::move(options));
}

auto snapshot_handle_value::create_snapshot(const environment::lock& lock, create_snapshot_options options) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock, [](const environment::lock& lock, snapshot_blob blob) -> auto {
		auto size = blob.bytes().size();
		auto buffer = js::transfer_in_strict<js::napi::local_of<js::array_buffer_tag>>(std::move(blob).acquire_ownership(), lock);
		return js::forward{js::napi::local_of<js::typed_array_tag_of<std::uint8_t>>::make(lock, buffer, 0, size)};
	});
	auto remote_of = [](const js::tagged_external<host_module_handle>& module) -> auto { return module->module_record(); };
	auto params = js::iv8::isolated::snapshot_agent::finish_params{
		.entrypoints = std::vector{
			std::from_range,
			std::views::zip(options.names | std::views::as_rvalue, options.entrypoints | std::views::transform(remote_of)) |
				std::views::transform([](auto entry) -> auto {
					auto [ specifier, module ] = std::move(entry);
					return std::pair{std::move(specifier), std::move(module)};
				}),
		},
		.capabilities = std::exchange(capabilities_, {}),
		.modules = std::vector{std::from_range, options.link_record.modules | std::views::transform(remote_of)},
		.payload = std::move(options.link_record.payload),
	};
	auto storage = std::exchange(storage_, nullptr);
	open(storage).finish(
		std::move(params),
		[ resolver = std::move(resolver) ](std::expected<snapshot_blob, js::error_value> result) mutable -> void {
			if (result) {
				resolver(*std::move(result));
			} else {
				resolver.reject(std::move(result).error());
			}
		}
	);
	return js::forward{promise};
}

auto snapshot_handle_value::dispose_async(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock);
	if (auto snapshot = std::exchange(storage_, nullptr)) {
		snapshot->close([ resolver = std::move(resolver) ] mutable -> void {
			resolver.resolve(js::undefined{});
		});
	} else {
		resolver.resolve(js::undefined{});
	}
	return js::forward{promise};
}

auto snapshot_handle_value::instantiate_runtime(const environment::lock& lock) -> forward_promise_type {
	auto& storage = open(storage_);
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, js::iv8::shared_remote<js::iv8::module_record> module_record) -> auto {
			return js::forward{host_module_handle::class_template(lock)->construct(lock, agent_handle{nullptr}, std::move(module_record))};
		}
	);
	storage.schedule(
		[](const snapshot_agent_storage::lock& lock, auto resolver) -> void {
			auto platform_lock = js::iv8::isolated::platform_isolate_lock{lock, *lock};
			resolver(make_shared_remote(lock, runtime_interface::instantiate_for_snapshot(platform_lock)));
		},
		std::move(resolver)
	);
	return js::forward{promise};
}

auto snapshot_handle_value::snapshot_modules(const environment::lock& lock) -> forward_promise_type {
	auto& storage = open(storage_);
	auto [ promise, resolver ] = make_promise(lock, [](const environment::lock& lock, std::vector<named_module_type> records) -> auto {
		return named_modules_result(lock, agent_handle{nullptr}, std::move(records));
	});
	auto declared = std::vector<named_module_type>{};
	declared.reserve(capabilities_.size() + native_modules_.size());
	declared.append_range(
		capabilities_ | std::views::transform([](const capability_type& capability) -> named_module_type {
			return {capability.name, capability.module};
		})
	);
	declared.append_range(native_modules_);
	storage.schedule(
		[](const snapshot_agent_storage::lock& lock, auto resolver, auto declared) -> void {
			// Collect entrypoint & snapshot modules
			auto context_lock = js::iv8::context_managed_lock{lock, lock->scratch_context()};
			auto snapshot = acquire_snapshot_modules(context_lock);
			auto modules = std::move(snapshot ? *snapshot : snapshot.emplace()).modules;
			// Append declared modules
			modules.append_range(std::views::as_rvalue(declared));
			resolver(std::move(modules));
		},
		std::move(resolver),
		std::move(declared)
	);
	return js::forward{promise};
}

auto snapshot_handle_value::class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<snapshot_handle_value>> {
	return lock->class_template(
		std::type_identity<snapshot_handle_value>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"SnapshotCreator">},
			js::class_method{util::str<"compileModule">, std::cw<&snapshot_handle_value::compile_module>},
			js::class_method{util::str<"createSnapshot">, std::cw<&snapshot_handle_value::create_snapshot>},
			js::class_method{util::str<"disposeAsync">, std::cw<&snapshot_handle_value::dispose_async>},
			js::class_method{util::str<"instantiateRuntime">, std::cw<&snapshot_handle_value::instantiate_runtime>},
			js::class_method{util::str<"snapshotModules">, std::cw<&snapshot_handle_value::snapshot_modules>},
			js::class_static{util::str<"create">, &create},
		}
	);
}

} // namespace backend_napi_v8
