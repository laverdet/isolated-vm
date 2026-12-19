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
	[]<class Get>(const js::static_accessor<Get, std::nullptr_t>& accessor) constexpr {
		auto [ get, get_length ] = make_free_function<platform_isolate_lock>(accessor.get);
		return std::array{stateless_callback_of(std::move(get))};
	},
	[]<class Get, class Set>(const js::static_accessor<Get, Set>& accessor) constexpr {
		auto [ get, get_length ] = make_free_function<platform_isolate_lock>(accessor.get);
		auto [ set, set_length ] = make_free_function<platform_isolate_lock>(accessor.set);
		return std::array{
			stateless_callback_of(std::move(get)),
			stateless_callback_of(std::move(set)),
		};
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

// Count of callbacks `stateless_callbacks_of` yields, recursing into dictionaries
constexpr auto stateless_callback_count = util::overloaded{
	[]<class... Types>(this const auto& self, std::type_identity<js::tagged_tuple<js::dictionary_tag, Types...>> /*interface*/) consteval -> std::size_t {
		return (std::size_t{0} + ... + self(std::type_identity<typename Types::second_type>{}));
	},
	[]<class Property>(this const auto& /*self*/, std::type_identity<Property> /*property*/) consteval -> std::size_t {
		return std::tuple_size_v<decltype(stateless_callbacks_of(std::declval<const Property&>()))>;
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
				auto addresses = std::vector<std::intptr_t>{};
				addresses.reserve((std::size_t{0} + ... + stateless_callback_count(std::type_identity<Interfaces>{})));
				const auto append = util::overloaded{
					// Dictionary entries, recursively
					[]<class... Types>(this const auto& self, const js::tagged_tuple<js::dictionary_tag, Types...>& interface) -> void {
						const auto& [... entries ] = interface;
						(..., self(entries.second));
					},
					// Function, accessor, or class template
					[ & ](this const auto& /*self*/, const auto& property) -> void {
						constexpr auto address_of = [](v8::FunctionCallback callback) -> std::intptr_t {
							return reinterpret_cast<std::intptr_t>(callback);
						};
						addresses.append_range(stateless_callbacks_of(property) | std::views::transform(address_of));
					},
				};
				(..., append(interfaces));
				return addresses;
			}()
		} {}

} // namespace js::iv8::isolated
