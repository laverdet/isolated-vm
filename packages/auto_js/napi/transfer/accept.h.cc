export module napi_js:accept;
import :lock;
import :utility;
import :value;
import std;
import util;

namespace js::napi {

// napi reference acceptor
struct reaccept_napi_value {
		using reference_type = napi_value;

		constexpr auto operator()(std::type_identity<napi_value> /*type*/, napi_value value) const -> napi_value {
			return value;
		}

		template <class Tag>
		constexpr auto operator()(std::type_identity<local_of<Tag>> /*type*/, napi_value value) const -> local_of<Tag> {
			return local_of<Tag>::from(value);
		}
};

// Napi acceptor which does not need specialized environment type
struct accept_basic_napi_value {
	public:
		explicit accept_basic_napi_value(auto* /*transfer*/, environment_lock_witness lock) : lock_{lock} {}

		// Declare reference provider
		using accept_reference_type = reaccept_napi_value;

		// undefined & null
		auto operator()(undefined_tag tag, visit_holder visit, std::monostate subject) const -> local_of<undefined_tag>;
		auto operator()(undefined_tag tag, visit_holder visit, const auto& /*subject*/) const -> local_of<undefined_tag> {
			return (*this)(tag, visit, std::monostate{});
		}

		auto operator()(null_tag tag, visit_holder visit, std::nullptr_t subject) const -> local_of<null_tag>;
		auto operator()(null_tag tag, visit_holder visit, const auto& /*subject*/) const -> local_of<null_tag> {
			return (*this)(tag, visit, nullptr);
		}

		// boolean
		auto operator()(boolean_tag tag, visit_holder visit, bool subject) const -> local_of<boolean_tag>;
		auto operator()(boolean_tag tag, visit_holder visit, auto&& subject) const -> local_of<boolean_tag> {
			return (*this)(tag, visit, bool{std::forward<decltype(subject)>(subject)});
		}

		// number
		auto operator()(number_tag_of<double> tag, visit_holder visit, double subject) const -> local_of<number_tag_of<double>>;
		auto operator()(number_tag_of<std::int32_t> tag, visit_holder visit, std::int32_t subject) const -> local_of<number_tag_of<std::int32_t>>;
		auto operator()(number_tag_of<std::uint32_t> tag, visit_holder visit, std::uint32_t subject) const -> local_of<number_tag_of<std::uint32_t>>;

		auto operator()(number_tag /*tag*/, visit_holder visit, auto&& subject) const -> local_of<number_tag> {
			return (*this)(number_tag_of<double>{}, visit, double{std::forward<decltype(subject)>(subject)});
		}

		template <class Type>
		auto operator()(number_tag_of<Type> tag, visit_holder visit, Type subject) const -> local_of<number_tag_of<Type>> {
			auto value = (*this)(tag, visit, std::int32_t{std::forward<decltype(subject)>(subject)});
			return local_of<number_tag_of<Type>>::from(value);
		}

		template <class Type>
		auto operator()(number_tag_of<Type> tag, visit_holder visit, auto&& subject) const -> local_of<number_tag_of<Type>> {
			return (*this)(tag, visit, Type{std::forward<decltype(subject)>(subject)});
		}

		// string
		auto operator()(string_tag_of<char> tag, visit_holder visit, std::string_view subject) const
			-> js::referenceable_value<local_of<string_tag_of<char>>>;
		auto operator()(string_tag_of<char8_t> tag, visit_holder visit, std::u8string_view subject) const
			-> js::referenceable_value<local_of<string_tag_of<char8_t>>>;
		auto operator()(string_tag_of<char16_t> tag, visit_holder visit, std::u16string_view subject) const
			-> js::referenceable_value<local_of<string_tag_of<char16_t>>>;

		// forwarding strings
		auto operator()(string_tag /*tag*/, visit_holder visit, auto&& subject) const
			-> js::referenceable_value<local_of<string_tag>> {
			auto value = (*this)(string_tag_of<char16_t>{}, visit, std::u16string_view{std::forward<decltype(subject)>(subject)});
			return js::referenceable_value{local_of<string_tag>{*value}};
		}

		template <class Char>
		auto operator()(string_tag_of<Char> tag, visit_holder visit, std::convertible_to<std::basic_string_view<Char>> auto&& subject) const
			-> js::referenceable_value<local_of<string_tag_of<Char>>> {
			return (*this)(tag, visit, std::basic_string_view<Char>{std::forward<decltype(subject)>(subject)});
		}

		template <class Char>
		auto operator()(string_tag_of<Char> tag, visit_holder visit, auto&& subject) const
			-> js::referenceable_value<local_of<string_tag_of<Char>>> {
			auto as_view = [ & ](std::basic_string_view<Char> view) -> js::referenceable_value<local_of<string_tag_of<Char>>> {
				return (*this)(tag, visit, view);
			};
			if constexpr (requires { subject.view_string(as_view); }) {
				return subject.view_string(as_view);
			} else {
				return (*this)(tag, visit, std::basic_string<Char>{std::forward<decltype(subject)>(subject)});
			}
		}

		// bigint
		auto operator()(bigint_tag_of<std::int64_t> tag, visit_holder visit, std::int64_t subject) const
			-> js::referenceable_value<local_of<bigint_tag_of<std::int64_t>>>;
		auto operator()(bigint_tag_of<std::uint64_t> tag, visit_holder visit, std::uint64_t subject) const
			-> js::referenceable_value<local_of<bigint_tag_of<std::uint64_t>>>;
		auto operator()(bigint_tag_of<js::bigint> tag, visit_holder visit, const js::bigint& subject) const
			-> js::referenceable_value<local_of<bigint_tag_of<js::bigint>>>;
		auto operator()(bigint_tag_of<js::bigint> tag, visit_holder visit, js::bigint&& subject) const
			-> js::referenceable_value<local_of<bigint_tag_of<js::bigint>>>;

		auto operator()(bigint_tag /*tag*/, visit_holder visit, auto&& subject) const
			-> js::referenceable_value<local_of<bigint_tag>> {
			auto value = (*this)(bigint_tag_of<js::bigint>{}, visit, js::bigint{std::forward<decltype(subject)>(subject)});
			return js::referenceable_value{local_of<bigint_tag>{*value}};
		}

		template <class Type>
		auto operator()(bigint_tag_of<Type> tag, visit_holder visit, auto&& subject) const
			-> js::referenceable_value<local_of<bigint_tag_of<Type>>> {
			return (*this)(tag, visit, Type{std::forward<decltype(subject)>(subject)});
		}

		// date
		auto operator()(date_tag tag, visit_holder /*visit*/, js_clock::time_point subject) const
			-> js::referenceable_value<local_of<date_tag>>;
		auto operator()(date_tag tag, visit_holder visit, auto&& subject) const
			-> js::referenceable_value<local_of<date_tag>> {
			return (*this)(tag, visit, js_clock::time_point{std::forward<decltype(subject)>(subject)});
		}

		// error
		auto operator()(error_tag /*tag*/, visit_holder visit, const js::error_value& subject) const
			-> js::referenceable_value<local_of<error_tag>>;

		auto operator()(error_tag tag, visit_holder visit, const auto& subject) const
			-> js::referenceable_value<local_of<error_tag>> {
			return (*this)(tag, visit, js::error_value{subject});
		}

		// data blocks (array buffer, shared array buffer)
		auto operator()(array_buffer_tag tag, visit_holder visit, js::array_buffer&& subject) const
			-> js::referenceable_value<local_of<array_buffer_tag>>;
		auto operator()(array_buffer_tag tag, visit_holder visit, const js::array_buffer& subject) const
			-> js::referenceable_value<local_of<array_buffer_tag>>;
		auto operator()(shared_array_buffer_tag tag, visit_holder visit, js::shared_array_buffer&& subject) const
			-> js::referenceable_value<local_of<shared_array_buffer_tag>>;
		auto operator()(shared_array_buffer_tag tag, visit_holder visit, const js::shared_array_buffer& subject) const
			-> js::referenceable_value<local_of<shared_array_buffer_tag>>;

		// array buffers claimed by a transfer list delegate
		template <class Subject>
		auto operator()(array_buffer_tag tag, visit_holder visit, js::transferred_value<Subject, js::array_buffer> subject) const
			-> js::referenceable_value<local_of<array_buffer_tag>> {
			return (*this)(tag, visit, *std::move(subject));
		}

		// data blocks from another runtime's tagged handles
		auto operator()(array_buffer_tag tag, visit_holder visit, const auto& subject) const
			-> js::referenceable_value<local_of<array_buffer_tag>> {
			return (*this)(tag, visit, js::array_buffer{subject});
		}

		auto operator()(shared_array_buffer_tag tag, visit_holder visit, const auto& subject) const
			-> js::referenceable_value<local_of<shared_array_buffer_tag>> {
			return (*this)(tag, visit, js::shared_array_buffer{subject});
		}

		// typed arrays & data view
		template <std::convertible_to<array_buffer_view_tag> Tag>
		auto operator()(this const auto& self, Tag /*tag*/, auto& visit, auto&& subject)
			-> js::referenceable_value<local_of<Tag>> {
			auto byte_offset = subject.byte_offset();
			auto length = subject.size();
			// TODO: We accept the nested `buffer` property as a `data_block` which means `make` needs to
			// invoke `is_arraybuffer` on it again even though we knew what it was a moment ago.
			auto buffer = local_of<data_block_tag>::from(visit(std::forward<decltype(subject)>(subject).buffer(), self));
			return js::referenceable_value{local_of<Tag>::make(self.lock(), buffer, byte_offset, length)};
		}

		// extras
		[[nodiscard]] auto lock() const -> environment_lock_witness { return lock_; }
		explicit operator napi_env() const { return napi_env{lock_}; }

	private:
		environment_lock_witness lock_;
};

// Generic napi acceptor which accepts all value types.
template <class Lock>
struct accept_napi_value;

template <class Lock>
struct accept_napi_value : accept_basic_napi_value {
	public:
		using accept_target_type = napi_value;
		explicit accept_napi_value(auto* transfer, const Lock& lock) :
				accept_basic_napi_value{transfer, lock},
				lock_{lock} {}
		using accept_basic_napi_value::operator();

		// function
		template <class Callback>
		auto operator()(function_prototype_tag /*tag*/, visit_holder /*visit*/, js::free_function<Callback> subject) const -> local_of<function_tag> {
			return local_of<function_tag>::make(lock(), std::forward<decltype(subject)>(subject));
		}

		// vectors
		auto operator()(this const auto& self, vector_tag /*tag*/, auto& visit, auto&& subject)
			-> js::deferred_receiver<local_of<vector_tag>, decltype(self), decltype(visit), decltype(subject)> {
			auto [... size ] = util::maybe_range_size(subject, 0);
			return {
				local_of<vector_tag>::from(napi::invoke(napi_create_array_with_length, napi_env{self}, size...)),
				std::forward_as_tuple(self, visit, std::forward<decltype(subject)>(subject)),
				[](local_of<vector_tag> array, auto& self, auto& visit, auto /*&&*/ subject) -> void {
					int ii = 0;
					for (auto&& element : util::into_range(std::forward<decltype(subject)>(subject))) {
						auto* item = napi_value{visit(std::forward<decltype(element)>(element), self)};
						napi::invoke0(napi_set_element, napi_env{self}, napi_value{array}, ii++, item);
					}
				},
			};
		}

		template <std::size_t Size>
		auto operator()(this const auto& self, tuple_tag<Size> /*tag*/, auto& visit, auto&& subject)
			-> js::deferred_receiver<local_of<vector_tag>, decltype(self), decltype(visit), decltype(subject)> {
			return {
				local_of<vector_tag>::from(napi::invoke(napi_create_array_with_length, napi_env{self}, Size)),
				std::forward_as_tuple(self, visit, std::forward<decltype(subject)>(subject)),
				[](local_of<vector_tag> array, auto& self, auto& visit, auto /*&&*/ tuple) -> void {
					constexpr auto [... indices ] = util::sequence<Size>;
					(..., [ & ] -> void {
						// nb: This is forwarded to *each* visitor. The visitor should be aware and only lvalue
						// reference members one at a time.
						auto* element = napi_value{visit(std::integral_constant<std::size_t, indices>{}, std::forward<decltype(tuple)>(tuple), self)};
						napi::invoke0(napi_set_element, napi_env{self}, napi_value{array}, indices, element);
					}());
				}
			};
		}

		// arrays & dictionaries
		auto operator()(this const auto& self, list_tag /*tag*/, auto& visit, auto&& subject)
			-> js::deferred_receiver<local_of<list_tag>, decltype(self), decltype(visit), decltype(subject)> {
			return {
				local_of<list_tag>::from(napi::invoke(napi_create_array, napi_env{self})),
				std::forward_as_tuple(self, visit, std::forward<decltype(subject)>(subject)),
				[](local_of<list_tag> array, auto& self, auto& visit, auto /*&&*/ subject) -> void {
					self.accept_entry_pair_vector(visit, array, std::forward<decltype(subject)>(subject));
				}
			};
		}

		auto operator()(this const auto& self, dictionary_tag /*tag*/, auto& visit, auto&& subject)
			-> js::deferred_receiver<local_of<dictionary_tag>, decltype(self), decltype(visit), decltype(subject)> {
			return {
				local_of<dictionary_tag>::from(napi::invoke(napi_create_object, napi_env{self})),
				std::forward_as_tuple(self, visit, std::forward<decltype(subject)>(subject)),
				[](local_of<dictionary_tag> object, auto& self, auto& visit, auto /*&&*/ subject) -> void {
					self.accept_entry_pair_vector(visit, object, std::forward<decltype(subject)>(subject));
				}
			};
		}

		auto accept_entry_pair_vector(this const auto& self, auto& visit, local_of<object_tag> target, auto&& subject) -> void {
			std::vector<napi_property_descriptor> properties;
			auto&& range = util::into_range(std::forward<decltype(subject)>(subject));
			properties.reserve(std::size(range));
			for (auto&& [ key, value ] : range) {
				auto* name = napi_value{visit.first(std::forward<decltype(key)>(key), self)};
				properties.emplace_back(napi_property_descriptor{
					.utf8name{},
					// TODO: `napi_define_properties` only works with string keys but the nested acceptor will
					// accept indexed properties as numeric napi values. `visit.first` should be invoked
					// against something that maybe resolves to `std::variant<int32_t, local_of<name_tag>>`.
					.name = napi::invoke(napi_coerce_to_string, napi_env{self}, name),

					.method{},
					.getter{},
					.setter{},
					.value = napi_value{visit.second(std::forward<decltype(value)>(value), self)},

					// NOLINTNEXTLINE(hicpp-signed-bitwise)
					.attributes = static_cast<napi_property_attributes>(napi_writable | napi_enumerable | napi_configurable),
					.data{},
				});
			}
			napi::invoke0(napi_define_properties, napi_env{self}, napi_value{target}, properties.size(), properties.data());
		}

		// structs
		template <std::size_t Size>
		auto operator()(this const auto& self, struct_tag<Size> /*tag*/, auto& visit, auto&& subject)
			-> js::deferred_receiver<local_of<dictionary_tag>, decltype(self), decltype(visit), decltype(subject)> {
			return {
				local_of<dictionary_tag>::from(napi::invoke(napi_create_object, napi_env{self})),
				std::forward_as_tuple(self, visit, std::forward<decltype(subject)>(subject)),
				[](local_of<dictionary_tag> object, auto& self, auto& visit, auto /*&&*/ subject) -> void {
					self.template accept_entry_pair_struct<Size>(visit, object, std::forward<decltype(subject)>(subject));
				}
			};
		}

		template <std::size_t Size>
		auto accept_entry_pair_struct(this const auto& self, auto& visit, local_of<object_tag> target, auto&& subject) -> void {
			// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
			std::array<napi_property_descriptor, Size> properties;
			constexpr auto [... indices ] = util::sequence<Size>;
			(..., [ & ] -> void {
				// nb: This is forwarded to *each* visitor. The visitor should be aware and only lvalue
				// reference members one at a time.
				auto accept_entry = accept_entry_pair<decltype(self), decltype(self)>{self};
				auto entry = visit(std::integral_constant<std::size_t, indices>{}, std::forward<decltype(subject)>(subject), accept_entry);
				// NOLINTNEXTLINE(modernize-type-traits)
				properties.at(indices) = {
					.utf8name{},
					.name = entry.first,

					.method{},
					.getter{},
					.setter{},
					.value = entry.second,

					// NOLINTNEXTLINE(hicpp-signed-bitwise)
					.attributes = static_cast<napi_property_attributes>(napi_writable | napi_enumerable | napi_configurable),
					.data{},
				};
			}());
			napi::invoke0(napi_define_properties, napi_env{self}, napi_value{target}, properties.size(), properties.data());
		}

		// extras
		// NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
		[[nodiscard]] auto lock() const -> const Lock& { return lock_; }

		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }

	private:
		Lock lock_;
};

// Forward `value_of<T>`
template <class Tag>
struct accept_napi_value_of {
	public:
		explicit accept_napi_value_of(auto* /*transfer*/) {}

		auto operator()(Tag /*tag*/, visit_holder /*visit*/, value_of<Tag> subject) const -> value_of<Tag> {
			return subject;
		}

		consteval static auto accept_tags_of() { return std::tuple{Tag{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

// `accept_napi_value` which also accepts host objects, through an `acceptor_delegate_of`
template <class Lock, class Delegate>
struct accept_napi_value_delegate : accept_napi_value<Lock> {
	public:
		accept_napi_value_delegate(auto* transfer, const Lock& lock, Delegate delegate) :
				accept_napi_value<Lock>{transfer, lock},
				delegate_{std::move(delegate)} {}
		using accept_napi_value<Lock>::operator();

		// host object
		auto operator()(host_object_tag /*tag*/, visit_holder /*visit*/, auto&& subject) const -> js::referenceable_value<local_of<object_tag>> {
			if (auto instance = delegate_(std::forward<decltype(subject)>(subject), this->lock())) {
				return js::referenceable_value{local_of<object_tag>{*instance}};
			} else {
				throw std::logic_error{"Unsupported host object"};
			}
		}

	private:
		Delegate delegate_;
};

// `local_of<object_tag>{}->assign(...)` implementation
struct object_assign_delegate {
	public:
		explicit object_assign_delegate(local_of<object_tag> object) : object_{object} {}
		auto operator*() const { return object_; }

	private:
		local_of<object_tag> object_;
};

auto local_for_object::assign(const auto& lock, auto source) const -> void {
	js::transfer_in<object_assign_delegate>(std::move(source), lock, object_assign_delegate{local_of{*this}});
}

template <class Meta, class Lock>
struct accept_object_assign {
	private:
		using accept_type = accept_value_with<Meta, accept_napi_value<Lock>>;

	public:
		using accept_target_type = napi::object_assign_delegate;
		accept_object_assign(auto* transfer, const Lock& lock, napi::object_assign_delegate object) :
				accept_{transfer, lock},
				object_{object} {}

		template <std::size_t Size>
		auto operator()(this const auto& self, tuple_tag<Size> /*tag*/, auto& visit, auto&& subject) -> napi::object_assign_delegate {
			self.accept_.template accept_entry_pair_struct<Size>(visit, *self.object_, std::forward<decltype(subject)>(subject));
			return self.object_;
		}

		consteval static auto types(auto recursive) { return accept_type::types(recursive); }

	private:
		accept_type accept_;
		napi::object_assign_delegate object_;
};

} // namespace js::napi

namespace js {

// Plain napi_value acceptor
template <>
struct accept_property_subject<napi_value> : std::type_identity<napi_value> {};

template <class Lock>
struct select_accept<napi_value, Lock> {
		using target_type = napi_value;
		template <class Meta, class Type>
		using accept = napi::accept_napi_value<Lock>;
};

// Tagged `local_of<T>` acceptor
template <>
struct accept_property_subject<napi::local_of<>> : std::type_identity<napi_value> {};

template <class Tag, class Lock>
struct select_accept<napi::local_of<Tag>, Lock> {
		using target_type = napi::local_of<Tag>;
		template <class Meta, class Type>
		using accept = accept_as<napi::local_of<Tag>, napi::accept_napi_value<Lock>>;
};

// An `acceptor_delegate_of` passed along with the lock selects the delegate acceptor
template <class Lock, acceptor_delegate_type Delegate>
struct select_accept<napi_value, Lock, Delegate> {
		using target_type = napi_value;
		template <class Meta, class Type>
		using accept = napi::accept_napi_value_delegate<Lock, Delegate>;
};

template <class Tag, class Lock, acceptor_delegate_type Delegate>
struct select_accept<napi::local_of<Tag>, Lock, Delegate> {
		using target_type = napi::local_of<Tag>;
		template <class Meta, class Type>
		using accept = accept_as<napi::local_of<Tag>, napi::accept_napi_value_delegate<Lock, Delegate>>;
};

// Forward `value_of<T>`
template <class Meta, class Tag>
struct accept<Meta, napi::value_of<Tag>> : napi::accept_napi_value_of<Tag> {
		using napi::accept_napi_value_of<Tag>::accept_napi_value_of;
};

// Object key lookup via napi
template <class Meta, auto Key, class Type>
struct accept_property_value<Meta, Key, Type, napi_value> {
	public:
		explicit constexpr accept_property_value(auto* transfer) :
				first{transfer},
				second{transfer} {}

		auto operator()(dictionary_tag /*tag*/, auto& visit, const auto& subject) const -> Type {
			if (auto local = first(std::type_identity<void>{}, visit.first); subject.has(local)) {
				return visit.second(subject.get(local), second);
			} else {
				return second(undefined_in_tag{}, visit.second, std::monostate{});
			}
		}

	private:
		mutable visit_key_literal<Key, napi_value> first;
		accept_value<Meta, Type> second;
};

// `local_of<object_tag>{}->assign(...)`
template <class Lock>
struct select_accept<napi::object_assign_delegate, Lock, napi::object_assign_delegate> {
		using target_type = napi::object_assign_delegate;
		template <class Meta, class Type>
		using accept = napi::accept_object_assign<Meta, Lock>;
};

} // namespace js
