module;
#include <cassert>
module backend_napi_v8;
import :agent;
import :capability;
import :compression;
import :encoding;
import :lock;
import :reference;
import :runtime;
import :url;
import :zone;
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
		// nb: Plain `Call` since v8 is the consumer of any throws
		std::ignore = function->Call(lock.context(), v8::Undefined(isolate), 0, nullptr);
	};
	lock.context()->GetMicrotaskQueue()->EnqueueMicrotask(lock.isolate(), run, *callback);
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
		std::ignore = v8::MaybeLocal<v8::Value>{}.ToLocalChecked();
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

// unhandled_rejection_handler
auto unhandled_rejection_handler::set(js::iv8::context_lock_witness lock, js::forward<v8::Local<js::iv8::Function>> handler) -> void {
	lock.context()->SetEmbedderDataV2(embedder_data_index, *handler);
}

auto unhandled_rejection_handler::report(js::iv8::isolate_lock_witness lock, v8::Local<v8::Context> context, v8::Local<v8::Promise> promise) noexcept -> void {
	assert(context->GetNumberOfEmbedderDataFields() <= embedder_data_index);
	auto handler = context->GetEmbedderDataV2(embedder_data_index).As<v8::Value>();
	if (handler->IsFunction()) {
		auto argv = std::array{promise->Result(), promise.As<v8::Value>()};
		std::ignore = handler.As<v8::Function>()->Call(context, v8::Undefined(lock.isolate()), argv.size(), argv.data());
	}
}

// runtime_interface
constexpr auto runtime_module_interface = js::tagged_tuple{
	js::dictionary_tag{},
	std::pair{util::str<"clockTime">, js::free_function{std::cw<&clock_time>}},
	std::pair{util::str<"enqueueMicrotask">, js::free_function{std::cw<&enqueue_microtask>}},
	std::pair{util::str<"getPromiseInternal">, js::free_function{std::cw<&get_promise_internal>}},
	std::pair{util::str<"getOwnNonIndexProperties">, js::free_function{std::cw<&get_own_non_index_properties>}},
	std::pair{util::str<"getProxyDetails">, js::free_function{std::cw<&get_proxy_details>}},
	std::pair{util::str<"parseURL">, js::free_function{std::cw<&parse_url>}},
	std::pair{util::str<"previewEntries">, js::free_function{std::cw<&preview_entries>}},
	std::pair{util::str<"setUnhandledPromiseRejectionHandler">, js::free_function{std::cw<&unhandled_rejection_handler::set>}},
	std::pair{util::str<"steadyClockTime">, js::free_function{std::cw<&steady_clock_time>}},
	std::pair{util::str<"transfer">, js::free_function{std::cw<&transfer>}},
	std::pair{util::str<"triggerFatalForTesting">, js::free_function{std::cw<&trigger_fatal_for_testing>}},
	std::pair{util::str<"updateURL">, js::free_function{std::cw<&update_url>}},
	std::pair{util::str<"Compressor">, compressor_handle::class_definition()},
	std::pair{util::str<"Decompressor">, decompressor_handle::class_definition()},
	std::pair{util::str<"Reference">, reference_handle::class_definition()},
	std::pair{util::str<"StringReader">, string_reader_handle::class_definition()},
	std::pair{util::str<"StringWriter">, string_writer_handle::class_definition()},
	std::pair{util::str<"Zone">, zone_handle::class_definition()},
};

runtime_interface::runtime_interface(std::monostate /*nothing*/, const agent_lock& lock) :
		exports_{make_unique_remote(lock, js::transfer_in<v8::Local<v8::ObjectTemplate>>(runtime_module_interface, lock))} {}

auto runtime_interface::instantiate(const agent_lock& lock) -> v8::Local<js::iv8::module_record> {
	auto origin = util::str<"isolated-vm:runtime">;
	return js::iv8::module_record::create_synthetic(lock, origin, runtime_module_interface, exports_->deref(util::slice(lock)));
}

auto runtime_interface::instantiate_for_snapshot(const js::iv8::isolated::platform_isolate_lock& lock) -> v8::Local<js::iv8::module_record> {
	auto origin = util::str<"isolated-vm:runtime">;
	auto exports = js::transfer_in<v8::Local<v8::ObjectTemplate>>(runtime_module_interface, lock);
	return js::iv8::module_record::create_synthetic(util::slice(lock), origin, runtime_module_interface, exports);
}

auto runtime_interface::snapshot_external_references() -> const js::iv8::isolated::external_references& {
	const static auto references =
		js::iv8::isolated::external_references{std::in_place, runtime_module_interface, capability_trampolines};
	return references;
}

} // namespace backend_napi_v8
