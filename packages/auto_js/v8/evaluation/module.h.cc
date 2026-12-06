module;
#include "auto_js/gcc_abi_tag.h"
export module v8_js:evaluation.module_record;
import :error;
import :evaluation.origin;
import :fixed_array;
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
		module_request(std::u16string specifier, attributes_type attributes) :
				attributes_{std::move(attributes)},
				specifier_{std::move(specifier)} {}

		[[nodiscard]] auto attributes() const -> const attributes_type& { return attributes_; }
		[[nodiscard]] auto attributes() && -> attributes_type { return std::move(attributes_); }
		[[nodiscard]] auto specifier() const -> const std::u16string& { return specifier_; }
		[[nodiscard]] auto specifier() && -> std::u16string { return std::move(specifier_); }

	private:
		attributes_type attributes_;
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

		// Runs the module graph and returns its completion, or `std::nullopt` for pending asynchronous
		// graphs
		auto evaluate(context_lock_witness lock) -> std::optional<expected_value_type>;
		template <class Lock, class Callback>
		auto evaluate(const Lock& lock, std::optional<Callback> callback) -> std::optional<expected_value_type>;
		auto link(context_lock_witness lock, module_link_record link_record) -> void;
		auto link(context_lock_witness lock) -> void;
		auto requests(context_lock_witness lock) -> std::vector<module_request>;

		static auto compile(context_lock_witness lock, auto source_text, iv8::source_origin origin) -> v8::MaybeLocal<module_record>;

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

		static auto synthetic_evaluation_steps(v8::Local<v8::Context> context, v8::Local<v8::Module> module) -> v8::MaybeLocal<v8::Promise>;

	private:
		static auto compile(context_lock_witness lock, v8::Local<v8::String> source_text, iv8::source_origin origin) -> v8::MaybeLocal<module_record>;
		static auto create_synthetic(
			isolate_lock_witness lock,
			v8::Local<v8::String> module_name,
			std::span<const v8::Local<v8::String>> export_names,
			v8::Local<v8::ObjectTemplate> exports
		) -> v8::Local<module_record>;
};

// ---

template <class Lock, class Callback>
auto module_record::evaluate(const Lock& lock, std::optional<Callback> callback) -> std::optional<expected_value_type> {
	auto completion = evaluate(lock);
	if (callback) {
		if (completion) {
			(*callback)(*completion);
		} else {
			// `Evaluate` returns the graph's existing top-level promise
			auto promise = unmaybe(Evaluate(lock.context()));
			switch (promise->State()) {
				case v8::Promise::kPending:
					{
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
					}
					break;
				case v8::Promise::kRejected:
					(*std::move(callback))(expected_value_type{std::unexpect, externalize_caught_error(lock, promise->Result())});
					break;
				case v8::Promise::kFulfilled:
					(*std::move(callback))(expected_value_type{std::in_place});
					break;
			}
		}
	}
	return completion;
}

auto module_record::compile(context_lock_witness lock, auto source_text, iv8::source_origin origin) -> v8::MaybeLocal<module_record> {
	auto local_source_text = js::transfer_in_strict<v8::Local<v8::String>>(std::move(source_text), lock);
	return compile(lock, local_source_text, std::move(origin));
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

} // namespace js::iv8
