module;
#include "auto_js/gcc_abi_tag.h"
export module v8_js:evaluation.module_record;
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
			js::struct_member{util::cw<"attributes">, &module_request::attributes_},
			js::struct_member{util::cw<"specifier">, &module_request::specifier_},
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

		auto evaluate(context_lock_witness lock) -> expected_value_type;
		auto link(context_lock_witness lock, module_link_record link_record) -> void;
		auto link(context_lock_witness lock) -> void;
		auto requests(context_lock_witness lock) -> std::vector<module_request>;

		static auto compile(context_lock_witness lock, auto source_text, iv8::source_origin origin) -> v8::MaybeLocal<module_record>;

		template <class... Types>
		static auto create_synthetic(isolate_lock_witness lock, auto origin, std::tuple<std::in_place_t, Types...> module_interface) -> v8::Local<module_record>;

		template <class... Types>
		static auto create_synthetic(isolate_lock_witness lock, auto origin, std::tuple<Types...> module_interface) -> v8::Local<module_record>;

		template <class Type>
		static auto create_synthetic(isolate_lock_witness lock, auto origin, std::vector<Type> module_interface) -> v8::Local<module_record>;

		static auto create_synthetic(
			isolate_lock_witness lock,
			v8::Local<v8::String> module_name,
			std::span<const v8::Local<v8::String>> export_names,
			std::span<const v8::Local<v8::Template>> export_values
		) -> v8::Local<module_record>;

	private:
		static auto compile(context_lock_witness lock, v8::Local<v8::String> source_text, iv8::source_origin origin) -> v8::MaybeLocal<module_record>;
		static auto synthetic_evaluation_steps(v8::Local<v8::Context> context, v8::Local<v8::Module> module) -> v8::MaybeLocal<v8::Promise>;
};

// ---

auto module_record::compile(context_lock_witness lock, auto source_text, iv8::source_origin origin) -> v8::MaybeLocal<module_record> {
	auto local_source_text = js::transfer_in_strict<v8::Local<v8::String>>(std::move(source_text), lock);
	return compile(lock, local_source_text, std::move(origin));
}

template <class... Types>
auto module_record::create_synthetic(isolate_lock_witness lock, auto origin, std::tuple<std::in_place_t, Types...> module_interface) -> v8::Local<module_record> {
	constexpr auto [... ii ] = util::sequence<sizeof...(Types)>;
	return create_synthetic(lock, origin, std::tuple{std::get<ii + 1>(module_interface)...});
}

template <class... Types>
auto module_record::create_synthetic(isolate_lock_witness lock, auto origin, std::tuple<Types...> module_interface) -> v8::Local<module_record> {
	const auto& [... entries ] = module_interface;
	auto origin_local = js::transfer_in_strict<v8::Local<v8::String>>(std::move(origin), lock);
	auto names = js::transfer_in_strict<std::array<v8::Local<v8::String>, sizeof...(Types)>>(std::tuple{std::get<0>(entries)...}, lock);
	auto exports = std::array{js::transfer_in_strict<v8::Local<v8::Template>>(std::get<1>(entries), lock)...};
	return create_synthetic(lock, origin_local, std::span{names}, std::span{exports});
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

} // namespace js::iv8
