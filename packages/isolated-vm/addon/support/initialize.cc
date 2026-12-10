module;
#include "auto_js/export_tag.h"
export module isolated_vm:support.initialize_fwd;
import :support.free_function;
import :value;
import auto_js;
import std;
import util;

namespace isolated_vm {
export namespace detail {
using make_addon_names = auto() -> std::vector<std::u16string>;
using accept_addon_values = auto(std::span<local_of<prototype_tag>>) -> void;
using instantiate_addon = auto(const basic_lock&, std::function_ref<accept_addon_values>) -> void;
} // namespace detail

export class addon {
	public:
		struct registration;

		template <class Type>
		explicit addon(std::type_identity<Type> /*environment*/, auto callback);
};

struct addon::registration {
		std::uint64_t identity;
		detail::make_addon_names* names;
		detail::instantiate_addon* instantiate;
		std::span<const runtime_callback_type> references;
		void* reserved{};
};

} // namespace isolated_vm

extern "C" {
ADDON_EXPORT const isolated_vm::addon::registration* isolated_vm_addon_registration_v1 = nullptr;
}

namespace isolated_vm {

// ---

// Return a `std::tuple` of either the names or values of the module namespace descriptor, ignoring
// `std::in_place` if it exists.
consteval auto get_descriptors(auto index, auto ns) {
	return util::overloaded{
		[ = ]<class... Types>(std::tuple<std::in_place_t, Types...> ns) {
			constexpr auto [... ii ] = util::sequence<sizeof...(Types)>;
			auto [... entries ] = std::make_tuple(std::get<ii + 1>(ns)...);
			return std::make_tuple(std::get<index>(entries)...);
		},
		[ = ](auto ns) {
			auto [... entries ] = ns;
			return std::tuple{std::get<index>(entries)...};
		}
	}(ns);
};

template <class Type>
addon::addon(std::type_identity<Type> /*environment*/, auto callback) {
	using callback_type = decltype(callback);
	static_assert(std::is_empty_v<callback_type>);

	// Wrapped in a closure to workaround:
	// https://gcc.gnu.org/bugzilla/show_bug.cgi?id=123821
	[] {
		// Exported names from the module
		constexpr auto make_names = [] -> std::vector<std::u16string> {
			constexpr auto names = get_descriptors(std::cw<0>, callback_type{}());
			// Check for duplicates (only at compile time)
			static_assert([ names ] {
				auto [... names_cw ] = names;
				auto names_vector = std::vector{js::transfer_strict<std::u16string>(names_cw)...};
				for (auto ii = names_vector.begin(); ii != names_vector.end(); ++ii) {
					auto remaining = std::ranges::subrange{std::next(ii), names_vector.end()};
					if (std::ranges::find(remaining, *ii) != remaining.end()) {
						throw std::runtime_error{"duplicate export name in isolated-vm addon"};
					}
				}
				return true;
			}());
			// Make `std::vector` of strings
			auto [... names_cw ] = names;
			return std::vector{js::transfer_strict<std::u16string>(names_cw)...};
		};

		// Instantiates export prototypes for the agent
		constexpr auto instantiate = [](const basic_lock& lock, std::function_ref<detail::accept_addon_values> make) -> void {
			constexpr auto values = get_descriptors(std::cw<1>, callback_type{}());
			constexpr auto size = std::tuple_size_v<decltype(values)>;
			auto vm_values = js::transfer_in_strict<std::array<local_of<prototype_tag>, size>>(values, lock);
			make(std::span{vm_values});
		};

		// Collect tuple of stateless / snapshot function types
		constexpr static auto [... functions ] = [] consteval {
			constexpr auto collect = util::overloaded{
				[]<class Function>(const js::free_function<Function>& function) consteval {
					auto [ callback, length ] = make_free_function<const runtime_lock&>(function.callback);
					using function_type = decltype(callback);
					if constexpr (std::is_empty_v<function_type>) {
						return std::make_tuple(std::pair{type<Function>, type<function_type>});
					} else {
						return std::tuple{};
					}
				},
				[](const auto& /*value*/) consteval { return std::tuple{}; },
			};
			auto [... value ] = get_descriptors(std::cw<1>, callback_type{}());
			return std::tuple_cat(collect(value)...);
		}();

		// Derive module identity
		constexpr auto identity = [ = ] consteval -> std::uint64_t {
			auto [... name ] = get_descriptors(std::cw<0>, callback_type{}());
			return util::combine_hashes(
				util::type_hash64<type_t<functions.first>>...,
				util::fnv1a_hash64(util::constant_wrapper_view{name})...
			);
		}();

		// References table for trampoline functions
		using references_array_type = std::array<runtime_callback_type, sizeof...(functions)>;
		constexpr static auto references = references_array_type{stateless_callback<type_t<functions.second>>...};

		// Module registration
		constexpr static auto registration = addon::registration{
			.identity = identity,
			.names = make_names,
			.instantiate = instantiate,
			.references = references,
		};
		isolated_vm_addon_registration_v1 = &registration;
	}();
}

} // namespace isolated_vm
