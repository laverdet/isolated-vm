export module v8_js:isolated.external_references;
import :callback;
import :isolated.platform;
import auto_js;
import std;
import util;
import v8;

namespace js::iv8::isolated {

// Snapshot external references, for `v8::Isolate::CreateParams::external_references`
export class external_references {
	public:
		// The callbacks of a synthetic module interface, made with `platform_isolate_lock`. The identity
		// is the interface's type, so it changes when the list of exports does.
		template <class... Types>
		explicit external_references(const js::tagged_tuple<js::dictionary_tag, Types...>& module_interface);

		[[nodiscard]] auto identity() const -> std::uint64_t { return identity_; }
		[[nodiscard]] auto table() const -> std::span<const std::intptr_t> { return table_; }

	private:
		external_references(std::uint64_t identity, std::span<const std::intptr_t> addresses);

		std::uint64_t identity_;
		std::vector<std::intptr_t> table_;
};

// ---

constexpr auto stateless_callbacks_of = util::overloaded{
	[]<class Function>(const js::free_function<Function>& function) constexpr {
		auto [ callback, length ] = make_free_function<platform_isolate_lock>(function.callback);
		return std::array{stateless_callback_of(std::move(callback))};
	},
	[]<class Type, class... Rest>(const js::class_template<Type, Rest...>& class_template) constexpr -> auto {
		constexpr auto member_callback = []<class Property>(const Property& property) constexpr -> v8::FunctionCallback
			requires(Property::scope == js::class_property_scope::prototype) {
				auto [ function, length ] = make_member_function<platform_isolate_lock, Type>(property.function);
				return stateless_callback_of(std::move(function));
			};
		constexpr auto static_callback = []<class Property>(const Property& property) constexpr -> v8::FunctionCallback
			requires(Property::scope == js::class_property_scope::constructor) {
				auto [ function, length ] = make_free_function<platform_isolate_lock>(property.function);
				return stateless_callback_of(std::move(function));
			};
		constexpr auto callback_of = util::overloaded{member_callback, static_callback};
		auto [ construct, length ] = make_constructor_function<platform_isolate_lock, Type>(class_template.constructor.function);
		const auto [... properties ] = class_template.properties;
		return std::array{stateless_callback_of(std::move(construct)), callback_of(properties)...};
	},
};

template <class... Types>
external_references::external_references(const js::tagged_tuple<js::dictionary_tag, Types...>& module_interface) :
		external_references{
			util::type_hash64<js::tagged_tuple<js::dictionary_tag, Types...>>,
			[ & ] -> std::vector<std::intptr_t> {
				const auto& [... entries ] = module_interface;
				auto address_of = [](v8::FunctionCallback callback) -> std::intptr_t { return reinterpret_cast<std::intptr_t>(callback); };
				auto addresses = std::vector<std::intptr_t>{};
				(..., addresses.append_range(stateless_callbacks_of(entries.second) | std::views::transform(address_of)));
				return addresses;
			}()
		} {}

} // namespace js::iv8::isolated
