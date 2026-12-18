export module auto_js:function;
import :property;
import :visit;
import std;

namespace js {

// Non-constructor, non-member function
export template <class Callback>
struct free_function {
		explicit constexpr free_function(Callback callback) :
				callback{std::move(callback)} {}

		Callback callback;
		constexpr static auto name = std::string_view{};
};

template <class Function>
struct visit<void, free_function<Function>> {
		template <class Accept, class Template>
		constexpr auto operator()(Template&& function, const Accept& accept) const -> accept_target_t<Accept> {
			return accept(function_prototype_tag{}, *this, std::forward<Template>(function));
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

template <class Get, class Set>
struct visit<void, static_accessor<Get, Set>> {
		template <class Accept, class Template>
		constexpr auto operator()(Template&& accessor, const Accept& accept) const -> accept_target_t<Accept> {
			return accept(accessor_prototype_tag{}, *this, std::forward<Template>(accessor));
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

// Class templates
template <class Type, class Constructor, class... Properties>
struct visit<void, class_template<Type, Constructor, Properties...>> {
		template <class Accept, class Template>
		constexpr auto operator()(Template&& class_template, const Accept& accept) const -> accept_target_t<Accept> {
			return accept(class_tag_of<Type>{}, *this, std::forward<Template>(class_template));
		}

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

} // namespace js
