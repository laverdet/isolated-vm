module;
#include "auto_js/chunk_view.h"
#include <cassert>
module v8_js;

namespace js::iv8 {

auto module_record::requests(context_lock_witness lock) -> std::vector<module_request> {
	auto requests_array = fixed_array{lock.context(), GetModuleRequests()};
	auto requests_view =
		requests_array |
		std::views::transform([ & ](v8::Local<v8::Data> value) -> module_request {
			auto request = value.As<v8::ModuleRequest>();
			auto specifier_handle = request->GetSpecifier().As<v8::String>();
			auto specifier = js::transfer_out_strict<std::u16string>(specifier_handle, lock);
			// [ key, value, location, ...[] ]
			auto attributes_array = fixed_array{lock.context(), request->GetImportAttributes()};
			if (attributes_array.size() == 0) {
				return {specifier, std::nullopt};
			}
			auto attributes_view =
				attributes_array |
				std::views::chunk(3) |
				std::views::transform([ & ](const auto& triplet) {
					auto value = v8::Local<v8::String>::Cast(util::at(triplet, 1));
					auto key = v8::Local<v8::String>::Cast(util::at(triplet, 0));
					auto entry = js::transfer_out_strict<std::array<std::u16string, 2>>(std::array{key, value}, lock);
					return std::pair{std::move(entry.at(0)), std::move(entry.at(1))};
				});
			return {specifier, module_request::attributes_type{std::from_range, attributes_view}};
		});
	return {std::from_range, std::move(requests_view)};
}

auto module_record::compile(
	context_lock_witness lock,
	v8::Local<v8::String> source_text,
	iv8::source_origin origin,
	std::span<const std::byte> code_cache,
	std::optional<bool>& code_cache_rejected
) -> v8::MaybeLocal<module_record> {
	auto location = origin.location.value_or(source_location{});
	auto maybe_resource_name = js::transfer_in_strict<v8::MaybeLocal<v8::String>>(std::move(origin).name, lock);
	auto resource_name = v8::Local<v8::String>{};
	// nb: Empty handle is ok for `v8::ScriptOrigin`
	std::ignore = maybe_resource_name.ToLocal(&resource_name);
	auto script_origin = v8::ScriptOrigin{
		resource_name,
		location.line,
		location.column,
		false,
		-1,
		v8::Local<v8::Value>{},
		false,
		false,
		true,
	};
	// nb: `v8::ScriptCompiler::Source` takes ownership of the `CachedData`
	auto source = v8::ScriptCompiler::Source{source_text, script_origin, make_consumed_code_cache(code_cache).release()};
	auto module = v8::ScriptCompiler::CompileModule(lock.isolate(), &source, make_code_cache_compile_options(code_cache));
	code_cache_rejected = make_code_cache_rejected(code_cache, source);
	return module.As<module_record>();
}

auto module_record::create_code_cache(isolate_lock_witness /*lock*/) -> js::array_buffer {
	assert(IsSourceTextModule());
	return acquire_code_cache(GetUnboundModuleScript());
}

auto module_record::create_synthetic(
	isolate_lock_witness lock,
	v8::Local<v8::String> module_name,
	std::span<const v8::Local<v8::String>> export_names,
	std::span<const v8::Local<v8::Template>> export_values
) -> v8::Local<module_record> {
	auto exports_template = v8::ObjectTemplate::New(lock.isolate());
	for (auto [ name, value ] : std::views::zip(export_names, export_values)) {
		exports_template->Set(name, value);
	}
	return create_synthetic(lock, module_name, export_names, exports_template);
}

auto module_record::create_synthetic(
	isolate_lock_witness lock,
	v8::Local<v8::String> module_name,
	std::span<const v8::Local<v8::String>> export_names,
	v8::Local<v8::ObjectTemplate> exports
) -> v8::Local<module_record> {
	auto synthetic_module = v8::Module::CreateSyntheticModule(lock.isolate(), module_name, export_names, synthetic_evaluation_steps, exports);
	return synthetic_module.As<module_record>();
}

auto module_record::synthetic_evaluation_steps(v8::Local<v8::Context> context, v8::Local<v8::Module> module) noexcept -> v8::MaybeLocal<v8::Promise> {
	auto lock = [ & ] -> context_lock_witness {
		auto isolate_witness = isolate_lock_witness::make_witness(v8::Isolate::GetCurrent());
		return context_lock_witness::make_witness(isolate_witness, context);
	}();
	// `ToLocalChecked()` used instead of `unmaybe` because this is a callback and these shouldn't
	// fail
	auto exports_template = module->GetSyntheticModuleHostDefinedOptions().As<v8::ObjectTemplate>();
	auto exports = exports_template->NewInstance(context).ToLocalChecked();
	auto names = exports->GetOwnPropertyNames(context).ToLocalChecked();
	for (auto ii = 0U; ii < names->Length(); ++ii) {
		auto name = names->Get(context, ii).ToLocalChecked().As<v8::String>();
		auto value = exports->Get(context, name).ToLocalChecked();
		module->SetSyntheticModuleExport(lock.isolate(), name, value).Check();
	}
	auto resolver = v8::Promise::Resolver::New(context).ToLocalChecked();
	resolver->Resolve(context, v8::Undefined(lock.isolate())).Check();
	return resolver->GetPromise();
}

auto module_record::link(context_lock_witness lock, module_link_record link_record) -> void {
	// Initialize link state
	auto module_specifier_map = std::unordered_map<v8::Local<v8::Module>, unsigned, address_hash>{};
	auto module_id = 0U;
	for (auto ii = 0UZ; ii < link_record.payload.size();) {
		auto count = link_record.payload.at(ii);
		module_specifier_map.emplace(link_record.modules.at(module_id), static_cast<unsigned>(ii) + 1);
		ii += count + 1;
		++module_id;
	}

	// Linker implementation. Module link requests for the same module go in the same order as
	// `GetModuleRequests()`
	auto linker = [ & ](v8::Local<v8::Module> referrer, std::size_t index) noexcept -> v8::Local<v8::Module> {
		auto it = module_specifier_map.find(referrer);
		if (it == module_specifier_map.end()) {
			std::terminate();
		}
		return link_record.modules.at(link_record.payload.at(it->second + index));
	};
	thread_local auto* linker_ptr = std::add_pointer_t<decltype(linker)>{nullptr};
	auto linker_ptr_stack = util::scope_stack{linker_ptr, &linker};

	// v8 linker callback
	auto v8_callback = v8::Module::ResolveModuleByIndexCallback{
		[](
			v8::Local<v8::Context> /*context*/,
			std::size_t module_request_index,
			v8::Local<v8::Module> referrer
		) -> v8::MaybeLocal<v8::Module> {
			return (*linker_ptr)(referrer, module_request_index);
		}
	};
	// nb: It is strange that we need js here.
	auto allow_js = v8::Isolate::AllowJavascriptExecutionScope{lock.isolate()};
	unmaybe(InstantiateModule(lock.context(), v8_callback));
}

auto module_record::link(context_lock_witness lock) -> void {
	// Probably a synthetic module
	auto v8_callback = v8::Module::ResolveModuleByIndexCallback{
		[](
			v8::Local<v8::Context> /*context*/,
			std::size_t /*module_request_index*/,
			v8::Local<v8::Module> /*referrer*/
		) -> v8::MaybeLocal<v8::Module> {
			std::terminate();
		}
	};
	unmaybe(InstantiateModule(lock.context(), v8_callback));
}

auto module_record::evaluate(context_lock_witness lock) -> bool {
	auto promise = [ & ] -> auto {
		auto allow_js = v8::Isolate::AllowJavascriptExecutionScope{lock.isolate()};
		return unmaybe(Evaluate(lock.context()));
	}();
	if (IsGraphAsync()) {
		return false;
	} else {
		switch (promise->State()) {
			default: return true;
			case v8::Promise::kRejected:
				lock.isolate()->ThrowException(promise->Result());
				throw pending_error{};
		}
	}
}

// hosted_dynamic_import_delegate
auto hosted_dynamic_import_delegate::operator()(
	context_lock_witness lock,
	// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
	v8::Local<v8::Value> callback,
	v8::Local<v8::Value> resource_name,
	v8::Local<v8::String> specifier,
	v8::Local<v8::FixedArray> import_attributes
) const -> v8::Local<v8::Promise> {
	auto context = lock.context();
	// `[ key, value, ... ]` -> `{ key: value }`, or `undefined` when the import has no attributes
	auto attributes = [ & ] -> v8::Local<v8::Value> {
		if (import_attributes->Length() == 0) {
			return v8::Undefined(lock.isolate());
		}
		auto attribute_entries =
			fixed_array{context, import_attributes} |
			std::views::chunk(2) |
			std::views::transform([](const auto& entry) -> auto {
				auto value = v8::Local<v8::Value>::Cast(util::at(entry, 1));
				auto key = v8::Local<v8::Value>::Cast(util::at(entry, 0));
				return std::pair{js::forward{key}, js::forward{value}};
			});
		return js::transfer_in<v8::Local<v8::Value>>(js::tagged_range_of{js::dictionary_tag{}, std::move(attribute_entries)}, lock);
	}();
	// The callback's result, or its throw, settles the import directly
	auto resolver = unmaybe(v8::Promise::Resolver::New(context));
	auto result = invoke_caught_error_scope(lock, [ & ] -> v8::Local<v8::Value> {
		if (!callback->IsFunction()) {
			throw js::type_error{u"Dynamic import is not supported"};
		}
		auto argv = std::array<v8::Local<v8::Value>, 3>{specifier, resource_name, attributes};
		return callback.As<Function>()->invoke(lock, argv);
	});
	if (result) {
		unmaybe(resolver->Resolve(context, *result));
	} else {
		unmaybe(resolver->Reject(context, result.error()));
	}
	// Each context instantiates the template once, so this is a lookup after the first import
	auto evaluate = unmaybe(evaluate_.Get(lock.isolate())->GetFunction(context));
	return unmaybe(resolver->GetPromise()->Then(context, evaluate));
}

auto hosted_dynamic_import_delegate::evaluate(context_lock_witness lock, v8::Local<module_record> record) -> js::forward<v8::Local<v8::Value>> {
	if (record->GetStatus() < v8::Module::kInstantiated) {
		throw js::runtime_error{u"Module has not been linked"};
	}
	// The namespace is available once linked; it settles when evaluation does
	auto allow_js = v8::Isolate::AllowJavascriptExecutionScope{lock.isolate()};
	auto evaluated = unmaybe(record->Evaluate(lock.context()));
	auto namespace_ = record->GetModuleNamespace();
	switch (evaluated->State()) {
		case v8::Promise::kFulfilled:
			return js::forward{namespace_};
		case v8::Promise::kRejected:
			evaluated->MarkAsHandled();
			lock.isolate()->ThrowException(evaluated->Result());
			throw pending_error{};
		case v8::Promise::kPending:
			{
				// Top-level await, so the namespace follows the settlement
				constexpr auto return_data = [](const v8::FunctionCallbackInfo<v8::Value>& info) -> void {
					info.GetReturnValue().Set(info.DataV2().As<v8::Value>());
				};
				auto on_evaluated = unmaybe(v8::Function::New(lock.context(), return_data, namespace_));
				return js::forward{unmaybe(evaluated->Then(lock.context(), on_evaluated)).As<v8::Value>()};
			}
		default: std::unreachable();
	}
}

} // namespace js::iv8
