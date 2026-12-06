module;
#include "auto_js/chunk_view.h"
module v8_js;
import :error;
import :evaluation.module_record;
import :fixed_array;
import auto_js;
import std;
import util;
import v8;

namespace js::iv8 {

auto module_record::requests(context_lock_witness lock) -> std::vector<module_request> {
	auto requests_array = fixed_array{lock.context(), GetModuleRequests()};
	auto requests_view =
		requests_array |
		std::views::transform([ & ](v8::Local<v8::Data> value) -> module_request {
			auto request = value.As<v8::ModuleRequest>();
			auto specifier_handle = request->GetSpecifier().As<v8::String>();
			auto specifier = js::transfer_out_strict<std::u16string>(specifier_handle, lock);
			auto attributes_view =
				// [ key, value, location, ...[] ]
				fixed_array{lock.context(), request->GetImportAttributes()} |
				std::views::chunk(3) |
				std::views::transform([ & ](const auto& triplet) {
					auto entry = js::transfer_out_strict<std::array<std::u16string, 2>>(
						std::array{
							util::at(triplet, 0).template As<v8::String>(),
							util::at(triplet, 1).template As<v8::String>()
						},
						lock
					);
					return std::pair{std::move(util::at(entry, 0)), std::move(util::at(entry, 1))};
				});
			return {specifier, module_request::attributes_type{std::from_range, attributes_view}};
		});
	return {std::from_range, std::move(requests_view)};
}

auto module_record::compile(context_lock_witness lock, v8::Local<v8::String> source_text, iv8::source_origin origin) -> v8::MaybeLocal<module_record> {
	auto location = origin.location.value_or(source_location{});
	auto maybe_resource_name = js::transfer_in_strict<v8::MaybeLocal<v8::String>>(std::move(origin).name, lock);
	v8::Local<v8::String> resource_name{};
	// nb: Empty handle is ok for `v8::ScriptOrigin`
	std::ignore = maybe_resource_name.ToLocal(&resource_name);
	const auto script_origin = v8::ScriptOrigin{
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
	v8::ScriptCompiler::Source source{source_text, script_origin};
	return v8::ScriptCompiler::CompileModule(lock.isolate(), &source).As<module_record>();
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

auto module_record::synthetic_evaluation_steps(v8::Local<v8::Context> context, v8::Local<v8::Module> module) -> v8::MaybeLocal<v8::Promise> {
	auto lock = [ & ] -> context_lock_witness {
		auto isolate_witness = isolate_lock_witness::make_witness(v8::Isolate::GetCurrent());
		return context_lock_witness::make_witness(isolate_witness, context);
	}();
	auto exports_template = module->GetSyntheticModuleHostDefinedOptions().As<v8::ObjectTemplate>();
	auto exports = unmaybe(exports_template->NewInstance(context));
	auto names = unmaybe(exports->GetOwnPropertyNames(context));
	for (auto ii = 0U; ii < names->Length(); ++ii) {
		auto name = unmaybe(names->Get(context, ii)).As<v8::String>();
		auto value = unmaybe(exports->Get(context, name));
		unmaybe(module->SetSyntheticModuleExport(lock.isolate(), name, value));
	}
	auto resolver = unmaybe(v8::Promise::Resolver::New(lock.context()));
	unmaybe(resolver->Resolve(lock.context(), v8::Undefined(lock.isolate())));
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
	auto linker = [ & ](v8::Local<v8::Module> referrer, std::size_t index) -> v8::Local<v8::Module> {
		auto it = module_specifier_map.find(referrer);
		if (it == module_specifier_map.end()) {
			throw js::runtime_error{u"Referrer module not found in link record"};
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

auto module_record::evaluate(context_lock_witness lock) -> std::optional<expected_value_type> {
	auto promise = [ & ] -> v8::Local<v8::Promise> {
		auto allow_js = v8::Isolate::AllowJavascriptExecutionScope{lock.isolate()};
		return unmaybe(Evaluate(lock.context()));
	}();
	if (IsGraphAsync()) {
		return std::nullopt;
	} else {
		switch (promise->State()) {
			case v8::Promise::kRejected: return expected_value_type{std::unexpect, externalize_caught_error(lock, promise->Result())};
			case v8::Promise::kFulfilled: return expected_value_type{std::in_place};
			default: return std::nullopt;
		}
	}
}

} // namespace js::iv8
