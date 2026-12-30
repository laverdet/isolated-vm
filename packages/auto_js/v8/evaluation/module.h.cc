module;
#include "auto_js/gcc_abi_tag.h"
export module v8_js:evaluation.module_record;
import :error;
import :evaluation.code_cache;
import :evaluation.origin;
import :fixed_array;
import :lock;
import :unmaybe;
import :weak_map;
import auto_js;
import std;
import util;
import v8;

namespace js::iv8 {

// Data about module `import` statement: `import {} from 'specifier' with { attributes }`
export class module_request {
	public:
		using attributes_type = js::dictionary<js::dictionary_tag, std::u16string, std::u16string>;
		module_request(std::u16string specifier, std::optional<attributes_type> attributes) :
				attributes_{std::move(attributes)},
				specifier_{std::move(specifier)} {}

		[[nodiscard]] auto attributes() const -> auto& { return attributes_; }
		[[nodiscard]] auto attributes() && -> auto { return std::move(attributes_); }
		[[nodiscard]] auto specifier() const -> auto& { return specifier_; }
		[[nodiscard]] auto specifier() && -> auto { return std::move(specifier_); }

	private:
		std::optional<attributes_type> attributes_;
		std::u16string specifier_;

	public:
		GCC_ABI_TAG constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"attributes">, &module_request::attributes_},
			js::struct_member{util::str<"specifier">, &module_request::specifier_},
		};
};

// Information needed to link module record
export struct module_link_record {
		// I guess actually these could be `std::span<T>` but they're coming from a vector anyway.
		std::vector<v8::Local<v8::Module>> modules;
		/** [[ count, module... ]... ] */
		std::vector<unsigned> payload;
};

// `v8::Module` utilities
export class module_record : public v8::Module {
	public:
		using expected_value_type = std::expected<undefined, js::error_value>;

		auto create_code_cache(isolate_lock_witness lock) -> js::array_buffer;
		auto evaluate(context_lock_witness lock) -> bool;
		template <class Lock, class Callback>
		auto evaluate(const Lock& lock, std::optional<Callback> callback) -> bool;
		auto link(context_lock_witness lock, module_link_record link_record) -> void;
		auto link(context_lock_witness lock) -> void;
		auto requests(context_lock_witness lock) -> std::vector<module_request>;

		static auto compile(
			context_lock_witness lock,
			auto source_text,
			iv8::source_origin origin,
			std::span<const std::byte> code_cache,
			std::optional<bool>& code_cache_rejected
		) -> v8::MaybeLocal<module_record>;

		template <class Type>
		static auto create_synthetic(isolate_lock_witness lock, auto origin, std::vector<Type> module_interface) -> v8::Local<module_record>;

		static auto create_synthetic(
			isolate_lock_witness lock,
			v8::Local<v8::String> module_name,
			std::span<const v8::Local<v8::String>> export_names,
			std::span<const v8::Local<v8::Template>> export_values
		) -> v8::Local<module_record>;

		template <class... Types>
		static auto create_synthetic(
			isolate_lock_witness lock,
			auto origin,
			const js::tagged_tuple<js::dictionary_tag, Types...>& module_interface,
			v8::Local<v8::ObjectTemplate> exports
		) -> v8::Local<module_record>;

		static auto synthetic_evaluation_steps(v8::Local<v8::Context> context, v8::Local<v8::Module> module) noexcept -> v8::MaybeLocal<v8::Promise>;

	private:
		static auto compile(
			context_lock_witness lock,
			v8::Local<v8::String> source_text,
			iv8::source_origin origin,
			std::span<const std::byte> code_cache,
			std::optional<bool>& code_cache_rejected
		) -> v8::MaybeLocal<module_record>;
		static auto create_synthetic(
			isolate_lock_witness lock,
			v8::Local<v8::String> module_name,
			std::span<const v8::Local<v8::String>> export_names,
			v8::Local<v8::ObjectTemplate> exports
		) -> v8::Local<module_record>;
};

// Implements `HostImportModuleDynamicallyCallback` through a JavaScript-hosted function
export class hosted_dynamic_import_delegate {
	public:
		hosted_dynamic_import_delegate(isolate_lock_witness lock, auto resolve_module);

		auto operator()(
			context_lock_witness lock,
			v8::Local<v8::Value> callback,
			v8::Local<v8::Value> resource_name,
			v8::Local<v8::String> specifier,
			v8::Local<v8::FixedArray> import_attributes
		) const -> v8::Local<v8::Promise>;

	private:
		static auto evaluate(context_lock_witness lock, v8::Local<module_record> record) -> js::forward<v8::Local<v8::Value>>;

		v8::Global<v8::FunctionTemplate> evaluate_;
};

// ---

template <class Lock, class Callback>
auto module_record::evaluate(const Lock& lock, std::optional<Callback> callback) -> bool {
	if (!callback) {
		return evaluate(lock);
	}
	auto promise = [ & ] -> auto {
		auto allow_js = v8::Isolate::AllowJavascriptExecutionScope{lock.isolate()};
		return unmaybe(Evaluate(lock.context()));
	}();
	if (IsGraphAsync()) {
		auto make_function = [ & ](auto reaction) -> v8::Local<v8::Function> {
			return js::transfer_in<v8::Local<v8::Function>>(js::free_function{std::move(reaction)}, lock);
		};
		auto on_fulfilled = make_function([ callback = *callback ]() mutable -> void {
			callback(expected_value_type{std::in_place});
		});
		auto on_rejected = make_function(
			[ callback = *std::move(callback) ](
				context_lock_witness lock,
				js::forward<v8::Local<v8::Value>> reason
			) mutable -> void {
				callback(expected_value_type{std::unexpect, externalize_caught_error(lock, *reason)});
			}
		);
		// `Then` runs PerformPromiseThen (abstract operation) directly
		auto allow_js = v8::Isolate::AllowJavascriptExecutionScope{lock.isolate()};
		unmaybe(promise->Then(lock.context(), on_fulfilled, on_rejected));
		return false;
	} else {
		switch (promise->State()) {
			default: std::unreachable();
			case v8::Promise::kRejected:
				{
					auto result = promise->Result();
					(*callback)(expected_value_type{std::unexpect, externalize_caught_error(lock, result)});
					lock.isolate()->ThrowException(result);
					throw pending_error{};
				}
			case v8::Promise::kFulfilled:
				(*callback)(expected_value_type{std::in_place});
				return true;
		}
	}
}

auto module_record::compile(
	context_lock_witness lock,
	auto source_text,
	iv8::source_origin origin,
	std::span<const std::byte> code_cache,
	std::optional<bool>& code_cache_rejected
) -> v8::MaybeLocal<module_record> {
	auto local_source_text = js::transfer_in_strict<v8::Local<v8::String>>(std::move(source_text), lock);
	return compile(lock, local_source_text, std::move(origin), code_cache, code_cache_rejected);
}

template <class Type>
auto module_record::create_synthetic(isolate_lock_witness lock, auto origin, std::vector<Type> module_interface) -> v8::Local<module_record> {
	auto origin_local = js::transfer_in_strict<v8::Local<v8::String>>(std::move(origin), lock);
	auto name_locals = std::vector<v8::Local<v8::String>>{};
	name_locals.reserve(module_interface.size());
	auto export_locals = std::vector<v8::Local<v8::Template>>{};
	export_locals.reserve(module_interface.size());
	for (auto& [ key, value ] : module_interface) {
		name_locals.push_back(js::transfer_in_strict<v8::Local<v8::String>>(std::move(key), lock));
		export_locals.push_back(js::transfer_in_strict<v8::Local<v8::Template>>(std::move(value), lock));
	}
	return create_synthetic(lock, origin_local, std::span{name_locals}, std::span{export_locals});
}

template <class... Types>
auto module_record::create_synthetic(
	isolate_lock_witness lock,
	auto origin,
	const js::tagged_tuple<js::dictionary_tag, Types...>& module_interface,
	v8::Local<v8::ObjectTemplate> exports
) -> v8::Local<module_record> {
	const auto& [... entries ] = module_interface;
	auto origin_local = js::transfer_in_strict<v8::Local<v8::String>>(std::move(origin), lock);
	auto names = js::transfer_in_strict<std::array<v8::Local<v8::String>, sizeof...(Types)>>(std::tuple{entries.first...}, lock);
	return create_synthetic(lock, origin_local, std::span{names}, exports);
}

hosted_dynamic_import_delegate::hosted_dynamic_import_delegate(isolate_lock_witness lock, auto resolve_module) :
		evaluate_{[ & ] -> v8::Global<v8::FunctionTemplate> {
			using resolve_type = decltype(resolve_module);
			return {
				lock.isolate(),
				js::transfer_in<v8::Local<v8::FunctionTemplate>>(
					js::free_function{util::bind{
						[](const resolve_type& resolve_module, context_lock_witness lock, js::forward<v8::Local<v8::Value>> module) -> auto {
							return evaluate(lock, resolve_module(lock, *module));
						},
						std::move(resolve_module),
					}},
					lock
				),
			};
		}()} {}

} // namespace js::iv8
