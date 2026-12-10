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
		// The callbacks of synthetic module interfaces, made with `platform_isolate_lock`
		template <class... Interfaces>
		explicit external_references(std::in_place_t /*in_place*/, const Interfaces&... interfaces);
		external_references(const external_references& base, std::uint64_t identity, std::span<const std::intptr_t> addresses);

		[[nodiscard]] auto identity() const -> std::uint64_t { return identity_; }
		[[nodiscard]] auto table() const -> std::span<const std::intptr_t> { return table_; }

	private:
		external_references(std::uint64_t identity, std::span<const std::intptr_t> addresses);

		std::uint64_t identity_;
		std::vector<std::intptr_t> table_;
};

// Function template for a stateless free function, with `data` as its callback data
export template <class Function>
auto make_stateless_function_template(const platform_isolate_lock& lock, const js::free_function<Function>& function, v8::Local<v8::Value> data) -> v8::Local<v8::FunctionTemplate>;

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

template <class Function>
auto make_stateless_function_template(
	const platform_isolate_lock& lock,
	const js::free_function<Function>& function,
	v8::Local<v8::Value> data
) -> v8::Local<v8::FunctionTemplate> {
	auto [ callback, length ] = make_free_function<platform_isolate_lock>(function.callback);
	return v8::FunctionTemplate::New(lock.isolate(), stateless_callback_of(std::move(callback)), data, v8::Local<v8::Signature>{}, length, v8::ConstructorBehavior::kThrow);
}

template <class... Interfaces>
external_references::external_references(std::in_place_t /*in_place*/, const Interfaces&... interfaces) :
		external_references{
			util::type_hash64<std::tuple<Interfaces...>>,
			[ & ] -> std::vector<std::intptr_t> {
				constexpr auto address_of = [](v8::FunctionCallback callback) -> std::intptr_t {
					return reinterpret_cast<std::intptr_t>(callback);
				};
				constexpr auto [... ii ] = util::sequence<sizeof...(Interfaces)>;
				auto addresses = std::vector<std::intptr_t>{};
				addresses.reserve((0 + ... + std::tuple_size_v<Interfaces...[ ii ]>));
				(..., [ & ] -> void {
					const auto& [... entries ] = interfaces...[ ii ];
					(..., addresses.append_range(stateless_callbacks_of(entries.second) | std::views::transform(address_of)));
				}());
				return addresses;
			}()
		} {}

} // namespace js::iv8::isolated
