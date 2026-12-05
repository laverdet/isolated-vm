export module napi_js:class_definitions;
import :api;
import :callback;
import std;
import util;

namespace js::napi {

template <class Type>
template <class... Args>
auto local_for_class_of<Type>::construct(const auto& lock, Args&&... args) const -> local_of<object_tag>
	requires std::constructible_from<Type, Args...> {
	// NOLINTNEXTLINE(readability-simplify-boolean-expr)
	if (false) {
		// nb: Fixes invalid `performance-unnecessary-value-param` lint errors when invoking this function
		std::ignore = std::tuple<std::remove_cvref_t<Args>...>{std::forward<Args>(args)...};
	}
	// NOLINTNEXTLINE(bugprone-use-after-move)
	return runtime_construct(lock, std::forward_as_tuple(std::forward<Args>(args)...), std::tuple{});
}

template <class Type>
template <class... HostArgs, class... RuntimeArgs>
auto local_for_class_of<Type>::runtime_construct(
	const auto& lock,
	std::tuple<HostArgs...> host_args,
	std::tuple<RuntimeArgs...> runtime_args
) const -> local_of<object_tag>
	requires std::constructible_from<Type, HostArgs...> {
	constexpr auto [... indices ] = util::sequence<sizeof...(HostArgs)>;
	auto instance = std::make_unique<Type>(std::get<indices>(std::move(host_args))...);
	return transfer_construct(lock, std::move(instance), std::move(runtime_args));
}

template <class Type>
template <class... Args>
auto local_for_class_of<Type>::transfer_construct(const auto& lock, auto instance, std::tuple<Args...> runtime_args) const -> local_of<object_tag> {
	using element_type = decltype(instance)::element_type;
	auto construct = [ & ](napi_value this_arg) -> napi_value {
		// Tag `this_arg`
		napi::invoke0(napi_type_tag_object, napi_env{lock}, this_arg, &type_tag_for<element_type>);

		// Wrap w/ finalizer
		return apply_finalizer(std::move(instance), [ & ](element_type* instance, node_api_basic_finalize finalize, void* hint) -> napi_value {
			napi::invoke0(napi_wrap, napi_env{lock}, this_arg, instance, finalize, hint, nullptr);
			return this_arg;
		});
	};

	// Now an external (of `internal_constructor`) gets passed to JavaScript for a moment and
	// hopefully it jumps into `construct`
	auto construct_ref = internal_constructor{construct};
	auto* construct_external = napi_value{local_of<external_tag>::make(lock, &construct_ref)};
	auto [... runtime_arg_values ] = js::transfer_in_strict<std::array<napi_value, sizeof...(Args)>>(std::move(runtime_args), lock);
	auto arg_vector = std::array{construct_external, runtime_arg_values...};
	auto* this_arg = napi::invoke(napi_new_instance, napi_env{lock}, napi_value{*this}, arg_vector.size(), arg_vector.data());
	return local_of<object_tag>::from(this_arg);
}

template <class Type>
template <class Environment>
auto local_for_class_of<Type>::make(const environment_lock_witness_of<Environment>& lock, const auto& class_template) -> local_of<class_tag_of<Type>> {
	// Make constructor callback
	auto [ construct_ptr, constructor_data ] =
		make_callback_storage(lock, make_constructor_function<Environment, Type>(class_template.constructor.function));
	static_assert(std::remove_cvref_t<decltype(class_template.constructor)>::disposition == property_disposition::function);
	static_assert(!requires { typename decltype(constructor_data)::element_type; });

	// Member function property descriptor
	const auto make_member_function_descriptor = [ & ]<class Property>(const Property& property) -> napi_property_descriptor
		requires(Property::scope == class_property_scope::prototype && Property::disposition == property_disposition::function) {
			constexpr auto u8_name = util::constant_wrapper_view{util::transcode_string<char8_t>(property.name)};
			auto [ callback, data ] = make_callback_storage(lock, make_member_function<Environment, Type>(property.function));
			static_assert(!requires { typename decltype(data)::element_type; });
			return {
				.utf8name = util::as_chars(u8_name.data()),
				.name{},

				.method = callback,
				.getter{},
				.setter{},
				.value{},

				// NOLINTNEXTLINE(hicpp-signed-bitwise)
				.attributes = static_cast<napi_property_attributes>(napi_writable | napi_configurable),
				.data = data,
			};
		};

	// Member getter property descriptor
	const auto make_member_getter_descriptor = [ & ]<class Property>(const Property& property) -> napi_property_descriptor
		requires(Property::scope == class_property_scope::prototype && Property::disposition == property_disposition::accessor) {
			constexpr auto u8_name = util::constant_wrapper_view{util::transcode_string<char8_t>(property.name)};
			auto [ callback, data ] = make_callback_storage(lock, make_member_function<Environment, Type>(property.function));
			static_assert(!requires { typename decltype(data)::element_type; });
			return {
				.utf8name = util::as_chars(u8_name.data()),
				.name{},

				.method{},
				.getter = callback,
				.setter{},
				.value{},

				.attributes = napi_configurable,
				.data = data,
			};
		};

	// Static function property descriptor
	const auto make_static_function_descriptor = [ & ]<class Property>(const Property& property) -> napi_property_descriptor
		requires(Property::scope == class_property_scope::constructor && Property::disposition == property_disposition::function) {
			constexpr auto u8_name = util::constant_wrapper_view{util::transcode_string<char8_t>(property.name)};
			auto [ callback, data ] = make_callback_storage(lock, make_free_function<Environment>(property.function));
			static_assert(!requires { typename decltype(data)::element_type; });
			return {
				.utf8name = util::as_chars(u8_name.data()),
				.name{},

				.method = callback,
				.getter{},
				.setter{},
				.value{},

				// NOLINTNEXTLINE(hicpp-signed-bitwise)
				.attributes = static_cast<napi_property_attributes>(napi_static | napi_writable | napi_configurable),
				.data = data,
			};
		};

	// Make class property descriptors
	const auto make_property_descriptor = util::overloaded{
		make_member_function_descriptor,
		make_member_getter_descriptor,
		make_static_function_descriptor,
	};
	const auto [... properties ] = class_template.properties;
	const auto property_descriptors = std::array<napi_property_descriptor, sizeof...(properties)>{
		// NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage)
		make_property_descriptor(properties)...
	};

	// Finally, define the class
	constexpr auto u8_name = util::constant_wrapper_view{util::transcode_string<char8_t>(class_template.constructor.name)};
	auto u8_c_name = util::as_chars(u8_name);
	auto result = napi::invoke(
		napi_define_class,
		napi_env{lock},
		u8_c_name.data(),
		u8_c_name.length(),
		construct_ptr,
		constructor_data,
		property_descriptors.size(),
		property_descriptors.data()
	);
	return js::napi::local_of<class_tag_of<Type>>::from(result);
}

} // namespace js::napi
