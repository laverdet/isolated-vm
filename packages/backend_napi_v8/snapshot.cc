module backend_napi_v8;
import :environment;
import :module_;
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

snapshot_handle_value::~snapshot_handle_value() {
	if (storage_) {
		storage_->close();
	}
}

auto snapshot_handle_value::create(const environment::lock& lock, std::optional<snapshot_options> cold) -> forward_promise_type {
	auto cold_blob = cold.transform([ & ](const snapshot_options& snapshot) -> auto {
		return snapshot.acquire_blob(lock);
	});
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, std::shared_ptr<snapshot_agent_storage> snapshot) -> auto {
			return js::forward{class_template(lock)->construct(lock, std::move(snapshot))};
		}
	);
	lock->cluster().make_snapshot_agent(
		runtime_interface::snapshot_external_references(),
		std::move(cold_blob),
		[ resolver = std::move(resolver) ](std::shared_ptr<snapshot_agent_storage> snapshot) mutable -> void {
			resolver(std::move(snapshot));
		}
	);
	return js::forward{promise};
}

auto snapshot_handle_value::compile_module(const environment::lock& lock, js::string_t source_text, compile_module_options options) -> forward_promise_type {
	return module_handle::compile(lock, open(storage_), std::move(source_text), std::move(options));
}

auto snapshot_handle_value::create_snapshot(const environment::lock& lock, create_snapshot_options options) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock, [](const environment::lock& lock, snapshot_blob blob) -> auto {
		auto size = blob.bytes().size();
		auto buffer = js::transfer_in_strict<js::napi::local_of<js::array_buffer_tag>>(std::move(blob).acquire_ownership(), lock);
		return js::forward{js::napi::local_of<js::typed_array_tag_of<std::uint8_t>>::make(lock, buffer, 0, size)};
	});
	auto remote_of = [](const js::tagged_external<module_handle>& module) -> auto { return module->module_record(); };
	auto params = js::iv8::isolated::snapshot_params{
		.entrypoints = std::vector{
			std::from_range,
			std::views::zip(options.entrypoints | std::views::transform(remote_of), options.names | std::views::as_rvalue) |
				std::views::transform([](auto entry) -> auto {
					auto [ module, specifier ] = std::move(entry);
					return std::pair{std::move(module), std::move(specifier)};
				}),
		},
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
			return js::forward{module_handle::class_template(lock)->construct(lock, std::move(module_record))};
		}
	);
	storage.schedule(
		[](const snapshot_agent_storage::lock& lock, auto resolver) -> void {
			auto platform_lock = js::iv8::isolated::platform_isolate_lock{util::slice(lock), *lock};
			resolver(make_shared_remote(lock, runtime_interface::instantiate_for_snapshot(platform_lock)));
		},
		std::move(resolver)
	);
	return js::forward{promise};
}

auto snapshot_handle_value::snapshot_modules(const environment::lock& lock) -> forward_promise_type {
	auto& storage = open(storage_);
	auto [ promise, resolver ] = make_promise(lock, snapshot_modules_result);
	storage.schedule(
		[](const snapshot_agent_storage::lock& lock, auto resolver) -> void {
			auto records = context_scope_operation(lock, lock->scratch_context(), [](const auto& lock) -> auto {
				return claim_snapshot_module_records(lock);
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
