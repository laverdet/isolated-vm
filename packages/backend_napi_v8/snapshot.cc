module backend_napi_v8;
import :environment;
import :module_;
import :snapshot;
import :utility;
import std;

namespace backend_napi_v8 {
using js::iv8::isolated::snapshot_agent_storage;
using js::iv8::isolated::snapshot_blob;

snapshot_handle_value::~snapshot_handle_value() {
	if (storage_) {
		storage_->close();
	}
}

auto snapshot_handle_value::create(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock, [](const environment::lock& lock, std::shared_ptr<snapshot_agent_storage> snapshot) -> auto {
		return js::forward{class_template(lock)->construct(lock, std::move(snapshot))};
	});
	lock->cluster().make_snapshot_agent([ resolver = std::move(resolver) ](std::shared_ptr<snapshot_agent_storage> snapshot) mutable -> void {
		resolver(std::move(snapshot));
	});
	return js::forward{promise};
}

auto snapshot_handle_value::compile_module(const environment::lock& lock, js::string_t source_text, compile_module_options options) -> forward_promise_type {
	if (!storage_) {
		throw js::runtime_error{u"Snapshot creator is closed"};
	}
	return module_handle::compile(lock, *storage_, std::move(source_text), std::move(options));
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
			std::views::zip(options.entrypoints | std::views::transform(remote_of), options.specifiers | std::views::as_rvalue) |
				std::views::transform([](auto entry) -> auto {
					auto [ module, specifier ] = std::move(entry);
					return std::pair{std::move(module), std::move(specifier)};
				}),
		},
		.modules = std::vector{std::from_range, options.link_record.modules | std::views::transform(remote_of)},
		.payload = std::move(options.link_record.payload),
	};
	auto storage = std::exchange(storage_, nullptr);
	if (!storage) {
		throw js::runtime_error{u"Snapshot creator is closed"};
	}
	storage->finish(std::move(params), [ resolver = std::move(resolver) ](std::expected<snapshot_blob, js::error_value> result) mutable -> void {
		if (result) {
			resolver(*std::move(result));
		} else {
			resolver.reject(std::move(result).error());
		}
	});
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

auto snapshot_handle_value::class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<snapshot_handle_value>> {
	return lock->class_template(
		std::type_identity<snapshot_handle_value>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"SnapshotCreator">},
			js::class_method{util::str<"compileModule">, util::fn<&snapshot_handle_value::compile_module>},
			js::class_method{util::str<"createSnapshot">, util::fn<&snapshot_handle_value::create_snapshot>},
			js::class_method{util::str<"disposeAsync">, util::fn<&snapshot_handle_value::dispose_async>},
			js::class_static{util::str<"create">, &create},
		}
	);
}

} // namespace backend_napi_v8
