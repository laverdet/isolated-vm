module;
#include <cassert>
module backend_napi_v8;
import :agent;
import :capability;
import :lock;
import :module_.agent;
import :reference.agent;
import :runtime;
import :runtime.compression;
import :runtime.encoding;
import :runtime.url;
import :runtime.zone;
import :script.agent;
import auto_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {

auto clock_time(js::iv8::context_lock_witness /*lock*/) -> double {
	auto now = std::chrono::system_clock::now();
	return duration_cast<js_clock::duration>(now.time_since_epoch()).count();
}

auto steady_clock_time(js::iv8::context_lock_witness /*lock*/) -> double {
	return agent_handle_value::steady_clock_time();
}

// `enqueueMicrotask`
auto enqueue_microtask(const realm_scope& lock, js::forward<v8::Local<js::iv8::Function>> callback) -> void {
	constexpr auto run = [](v8::Local<v8::Data> callback) -> void {
		auto function = callback.As<iv8::Function>();
		auto* isolate = v8::Isolate::GetCurrent();
		auto isolate_lock = js::iv8::isolate_lock_witness::make_witness(isolate);
		auto lock = js::iv8::context_lock_witness::make_witness(isolate_lock, function->GetCreationContextChecked(isolate));
		auto& executor = js::iv8::isolated::agent_host::get_current(isolate).executor();
		auto* zone = zone_handle::try_cast(isolate_lock, isolate->GetContinuationPreservedEmbedderData());
		auto timeout_scope = zone_handle::timeout_type::scope{executor, zone == nullptr ? nullptr : zone->timeout_timer()};
		auto try_catch = v8::TryCatch{isolate};
		try_catch.SetVerbose(true);
		std::ignore = function->Call(lock.context(), v8::Undefined(isolate), 0, nullptr);
		if (try_catch.HasTerminated()) {
			try_catch.ReThrow();
		}
	};
	lock.context()->GetMicrotaskQueue()->EnqueueMicrotask(lock.isolate(), run, *callback);
}

// `backgroundTime`
auto background_time(const realm_scope& lock) -> double {
	return duration_cast<js::js_clock::duration>(lock->cpu_time()->background.elapsed()).count();
}

// `dispose`
auto dispose(const realm_scope& lock) -> void {
	lock->sever();
	// `TerminateExecution()` only requests an interrupt, which isn't served immediately. A checked
	// entry through the JSON serializer will trigger the termination.
	[[maybe_unused]] auto result = v8::JSON::Stringify(lock.context(), v8::Undefined(lock.isolate()));
	assert(result.IsEmpty());
	assert(lock.isolate()->IsExecutionTerminating());
	throw js::iv8::pending_error{};
}

// `foregroundTime`
auto foreground_time(const realm_scope& lock) -> double {
	return duration_cast<js::js_clock::duration>(lock->cpu_time()->foreground.elapsed()).count();
}

// `getHeapStatistics`
auto get_heap_statistics(js::iv8::context_lock_witness lock) -> v8::HeapStatistics {
	auto heap = v8::HeapStatistics{};
	lock.isolate()->GetHeapStatistics(&heap);
	return heap;
}

// `getPromiseInternal`
auto get_promise_internal(js::iv8::context_lock_witness lock, js::forward<v8::Local<v8::Promise>> promise) -> js::forward<v8::Local<v8::Value>> {
	auto settled = [ & ](bool fulfilled) -> auto {
		return js::forward{js::transfer_in<v8::Local<v8::Value>>(std::tuple{fulfilled, js::forward{(*promise)->Result()}}, lock)};
	};
	switch ((*promise)->State()) {
		case v8::Promise::kPending: return js::forward{js::transfer_in<v8::Local<v8::Value>>(js::undefined{}, lock)};
		case v8::Promise::kFulfilled: return settled(true);
		case v8::Promise::kRejected: return settled(false);
	}
	std::unreachable();
}

// `getOwnNonIndexProperties`
auto get_own_non_index_properties(js::iv8::context_lock_witness lock, js::forward<v8::Local<v8::Object>> object) -> js::forward<v8::Local<v8::Value>> {
	auto names = js::iv8::unmaybe((*object)->GetPropertyNames(
		lock.context(),
		v8::KeyCollectionMode::kOwnOnly,
		v8::PropertyFilter::ONLY_ENUMERABLE,
		v8::IndexFilter::kSkipIndices,
		v8::KeyConversionMode::kConvertToString
	));
	return js::forward{names.As<v8::Value>()};
}

// `getProxyDetails`
auto get_proxy_details(js::iv8::context_lock_witness lock, js::forward<v8::Local<v8::Value>> value) -> js::forward<v8::Local<v8::Value>> {
	if ((*value)->IsProxy()) {
		auto proxy = (*value).As<v8::Proxy>();
		return js::forward{js::transfer_in<v8::Local<v8::Value>>(std::tuple{js::forward{proxy->GetTarget()}, js::forward{proxy->GetHandler()}}, lock)};
	} else {
		return js::forward{js::transfer_in<v8::Local<v8::Value>>(js::undefined{}, lock)};
	}
}

// `previewEntries`
auto preview_entries(js::iv8::context_lock_witness lock, js::forward<v8::Local<v8::Value>> value) -> js::forward<v8::Local<v8::Value>> {
	if ((*value)->IsObject()) {
		auto is_key_value = false;
		auto entries = v8::Local<v8::Array>{};
		if ((*value).As<v8::Object>()->PreviewEntries(&is_key_value).ToLocal(&entries)) {
			return js::forward{js::transfer_in<v8::Local<v8::Value>>(std::tuple{js::forward{entries.As<v8::Value>()}, is_key_value}, lock)};
		}
	}
	return js::forward{js::transfer_in<v8::Local<v8::Value>>(js::undefined{}, lock)};
}

// `transfer`
auto transfer(
	const realm_scope& lock,
	js::forward<v8::Local<v8::Value>> subject,
	std::optional<js::iv8::value_of<js::list_tag>> transfer
) -> js::forward<v8::Local<v8::Value>> {
	return js::forward{transfer_record::make(lock, *subject, transfer)};
}

// `triggerFatalForTesting`
auto trigger_fatal_for_testing(const realm_scope& /*lock*/) -> void {
	js::iv8::recovery_frame::invoke([] -> void {
		v8::MaybeLocal<v8::Value>{}.ToLocalChecked();
	});
}

// transfer_record
transfer_record::transfer_record(
	v8::Isolate* isolate,
	v8::Local<v8::Value> subject,
	std::optional<js::iv8::value_of<js::list_tag>> transfer
) :
		subject_{isolate, subject},
		transfer_{isolate, transfer ? v8::Local<v8::Array>{*transfer} : v8::Local<v8::Array>{}} {}

auto transfer_record::make(
	const realm_scope& lock,
	v8::Local<v8::Value> subject,
	std::optional<js::iv8::value_of<js::list_tag>> transfer
) -> v8::Local<v8::Value> {
	return external_type::make_collected(lock, lock.isolate(), subject, transfer);
}

auto transfer_record::match(v8::Local<v8::Value> value) -> transfer_record* {
	if (value->IsExternal()) {
		return value.As<external_type>()->try_cast();
	} else {
		return nullptr;
	}
}

auto transfer_record::subject(js::iv8::isolate_lock_witness lock) const -> v8::Local<v8::Value> {
	return subject_.Get(lock.isolate());
}

auto transfer_record::transfer(js::iv8::context_lock_witness lock) const -> js::iv8::value_of<js::list_tag> {
	return js::iv8::value_of{lock, transfer_.Get(lock.isolate())};
}

// Handler slot value: the function, or `undefined` when unset
auto handler_value(js::iv8::context_lock_witness lock, std::optional<js::forward<v8::Local<js::iv8::Function>>> handler) -> v8::Local<v8::Value> {
	if (handler) {
		return **handler;
	} else {
		return v8::Undefined(lock.isolate());
	}
}

// unhandled_rejection_handler
auto unhandled_rejection_handler::get(js::iv8::context_lock_witness lock) -> js::forward<v8::Local<v8::Value>> {
	return js::forward{unhandled_rejection_handler_context_slot.get(lock.context())};
}

auto unhandled_rejection_handler::set(js::iv8::context_lock_witness lock, std::optional<js::forward<v8::Local<js::iv8::Function>>> handler) -> void {
	unhandled_rejection_handler_context_slot.set(lock.context(), handler_value(lock, handler));
}

auto unhandled_rejection_handler::report(js::iv8::isolate_lock_witness lock, v8::Local<v8::Context> context, v8::Local<v8::Promise> promise) noexcept -> void {
	auto handler = unhandled_rejection_handler_context_slot.get(context);
	if (handler->IsFunction()) {
		auto argv = std::array{promise->Result(), promise.As<v8::Value>()};
		std::ignore = handler.As<v8::Function>()->Call(context, v8::Undefined(lock.isolate()), argv.size(), argv.data());
	}
}

// uncaught_exception_handler
auto uncaught_exception_handler::get(js::iv8::context_lock_witness lock) -> js::forward<v8::Local<v8::Value>> {
	return js::forward{uncaught_exception_handler_context_slot.get(lock.context())};
}

auto uncaught_exception_handler::set(js::iv8::context_lock_witness lock, std::optional<js::forward<v8::Local<js::iv8::Function>>> handler) -> void {
	uncaught_exception_handler_context_slot.set(lock.context(), handler_value(lock, handler));
}

auto uncaught_exception_handler::report(v8::Local<v8::Message> /*message*/, v8::Local<v8::Value> error) -> void {
	auto* isolate = v8::Isolate::GetCurrent();
	auto context = isolate->GetCurrentContext();
	if (context.IsEmpty()) {
		return;
	}
	auto handler = uncaught_exception_handler_context_slot.get(context);
	if (handler->IsFunction()) {
		auto argv = std::array{error};
		std::ignore = handler.As<v8::Function>()->Call(context, v8::Undefined(isolate), argv.size(), argv.data());
	}
}

// dynamic_import_handler
dynamic_import_handler::dynamic_import_handler(const agent_lock& lock) :
		delegate_{lock, std::cw<&dynamic_import_handler::unwrap_module>} {}

auto dynamic_import_handler::unwrap_module(js::iv8::context_lock_witness lock, v8::Local<v8::Value> value) -> v8::Local<js::iv8::module_record> {
	auto* handle = value->IsObject()
		? js::iv8::value_of<js::object_tag>{lock, value.As<v8::Object>()}.try_cast(std::type_identity<agent_module_handle>{})
		: nullptr;
	if (handle == nullptr) {
		throw js::type_error{u"Dynamic import handler did not return a Module"};
	}
	return handle->deref_out(lock);
}

auto dynamic_import_handler::get(js::iv8::context_lock_witness lock) -> js::forward<v8::Local<v8::Value>> {
	return js::forward{dynamic_import_handler_context_slot.get(lock.context())};
}

auto dynamic_import_handler::set(js::iv8::context_lock_witness lock, std::optional<js::forward<v8::Local<js::iv8::Function>>> handler) -> void {
	dynamic_import_handler_context_slot.set(lock.context(), handler_value(lock, handler));
}

auto dynamic_import_handler::import(
	v8::Local<v8::Context> context,
	v8::Local<v8::Data> /*host_defined_options*/,
	v8::Local<v8::Value> resource_name,
	v8::Local<v8::String> specifier,
	v8::Local<v8::FixedArray> import_attributes
) noexcept -> v8::MaybeLocal<v8::Promise> {
	auto isolate_lock = js::iv8::isolate_lock_witness::make_witness(v8::Isolate::GetCurrent());
	auto lock = realm_scope{js::iv8::context_lock_witness::make_witness(isolate_lock, context)};
	return js::iv8::invoke_internal_error_scope(lock, [ & ] -> auto {
		auto callback = dynamic_import_handler_context_slot.get(context);
		return lock->environment().dynamic_import().delegate_(lock, callback, resource_name, specifier, import_attributes);
	});
}

// runtime_interface
constexpr auto agent_interface = js::tagged_tuple{
	js::dictionary_tag{},
	std::pair{util::str<"backgroundTime">, js::static_accessor{std::cw<&background_time>}},
	std::pair{util::str<"compileScript">, js::free_function{std::cw<&agent_script_handle::compile>}},
	std::pair{util::str<"dispose">, js::free_function{std::cw<&dispose>}},
	std::pair{util::str<"enqueueMicrotask">, js::free_function{std::cw<&enqueue_microtask>}},
	std::pair{util::str<"foregroundTime">, js::static_accessor{std::cw<&foreground_time>}},
	std::pair{util::str<"getHeapStatistics">, js::free_function{std::cw<&get_heap_statistics>}},
	std::pair{util::str<"triggerFatalForTesting">, js::free_function{std::cw<&trigger_fatal_for_testing>}},
};

constexpr auto realm_interface = js::tagged_tuple{
	js::dictionary_tag{},
	std::pair{
		util::str<"dynamicImportHandler">,
		js::static_accessor{std::cw<&dynamic_import_handler::get>, std::cw<&dynamic_import_handler::set>},
	},
	std::pair{
		util::str<"uncaughtExceptionHandler">,
		js::static_accessor{std::cw<&uncaught_exception_handler::get>, std::cw<&uncaught_exception_handler::set>},
	},
	std::pair{
		util::str<"unhandledPromiseRejectionHandler">,
		js::static_accessor{std::cw<&unhandled_rejection_handler::get>, std::cw<&unhandled_rejection_handler::set>},
	},
};

constexpr auto types_interface = js::tagged_tuple{
	js::dictionary_tag{},
	std::pair{util::str<"getOwnNonIndexProperties">, js::free_function{std::cw<&get_own_non_index_properties>}},
	std::pair{util::str<"getPromiseInternal">, js::free_function{std::cw<&get_promise_internal>}},
	std::pair{util::str<"getProxyDetails">, js::free_function{std::cw<&get_proxy_details>}},
	std::pair{util::str<"previewEntries">, js::free_function{std::cw<&preview_entries>}},
};

constexpr auto url_interface = js::tagged_tuple{
	js::dictionary_tag{},
	std::pair{util::str<"parse">, js::free_function{std::cw<&parse_url>}},
	std::pair{util::str<"update">, js::free_function{std::cw<&update_url>}},
};

constexpr auto runtime_module_interface = js::tagged_tuple{
	js::dictionary_tag{},
	std::pair{util::str<"agent">, agent_interface},
	std::pair{util::str<"realm">, realm_interface},
	std::pair{util::str<"types">, types_interface},
	std::pair{util::str<"url">, url_interface},
	std::pair{util::str<"clockTime">, js::free_function{std::cw<&clock_time>}},
	std::pair{util::str<"steadyClockTime">, js::free_function{std::cw<&steady_clock_time>}},
	std::pair{util::str<"transfer">, js::free_function{std::cw<&transfer>}},
	std::pair{util::str<"Compressor">, compressor_handle::class_definition()},
	std::pair{util::str<"Decompressor">, decompressor_handle::class_definition()},
	std::pair{util::str<"Module">, agent_module_handle::class_definition()},
	std::pair{util::str<"Reference">, agent_reference_handle::class_definition()},
	std::pair{util::str<"Script">, agent_script_handle::class_definition()},
	std::pair{util::str<"StringReader">, string_reader_handle::class_definition()},
	std::pair{util::str<"StringWriter">, string_writer_handle::class_definition()},
	std::pair{util::str<"Zone">, zone_handle::class_definition()},
};

runtime_interface::runtime_interface(std::monostate /*nothing*/, const agent_lock& lock) :
		exports_{make_unique_remote(lock, js::transfer_in<v8::Local<v8::ObjectTemplate>>(runtime_module_interface, lock))} {}

auto runtime_interface::instantiate(const agent_lock& lock) -> v8::Local<js::iv8::module_record> {
	auto origin = util::str<"isolated-vm:runtime">;
	return js::iv8::module_record::create_synthetic(lock, origin, runtime_module_interface, exports_->deref(lock));
}

auto runtime_interface::instantiate_for_snapshot(const js::iv8::isolated::platform_isolate_lock& lock) -> v8::Local<js::iv8::module_record> {
	auto origin = util::str<"isolated-vm:runtime">;
	auto exports = js::transfer_in<v8::Local<v8::ObjectTemplate>>(runtime_module_interface, lock);
	return js::iv8::module_record::create_synthetic(lock, origin, runtime_module_interface, exports);
}

auto runtime_interface::snapshot_external_references() -> const js::iv8::isolated::external_references& {
	const static auto references =
		js::iv8::isolated::external_references{std::in_place, runtime_module_interface, capability_trampolines};
	return references;
}

} // namespace backend_napi_v8
