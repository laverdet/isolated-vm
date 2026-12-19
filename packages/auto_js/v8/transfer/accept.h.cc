export module v8_js:accept;
import :callback_storage;
import :handle.value;
import :hash;
import :transfer_allocator;
import :value;
import auto_js;
import std;
import util;
import v8;

namespace js::iv8 {

// Forward declaration from :callback
template <class Lock>
constexpr auto make_free_function(auto function);

// Heap size reserved per element of an dictionary or list
constexpr std::size_t heap_entry_estimate_bytes = 32;

auto reserve_heap_for_range(const auto& range) {
	constexpr auto reserve = [](std::size_t bytes) -> void {
		const auto& allocator = transfer_allocator::current();
		if (allocator && !allocator->reserve(bytes)) {
			throw js::range_error{u"Memory limit exceeded"};
		}
	};
	auto [... size ] = util::maybe_range_size(range);
	if constexpr (sizeof...(size) == 0) {
		return [ reserve ]() -> void { reserve(heap_entry_estimate_bytes); };
	} else {
		reserve((size * heap_entry_estimate_bytes)...);
		return []() -> void {};
	}
}

// Reference acceptor
struct reaccept_v8_value {
		using reference_type = v8::Local<v8::Data>;

		template <class Type>
		constexpr auto operator()(std::type_identity<v8::Local<Type>> /*type*/, v8::Local<v8::Data> subject) const -> v8::Local<Type> {
			return subject.As<Type>();
		}
};

// Base class for primitive acceptors. These require only an isolate lock.
struct accept_v8_primitive {
	public:
		accept_v8_primitive() = delete;
		explicit accept_v8_primitive(auto* /*transfer*/, const isolate_lock_witness& lock) :
				isolate_{lock.isolate()} {}

		[[nodiscard]] auto isolate() const -> v8::Isolate* { return isolate_; }

		// Declare reference provider
		using accept_reference_type = reaccept_v8_value;

		// undefined
		auto operator()(undefined_tag /*tag*/, visit_holder /*visit*/, const auto& /*subject*/) const -> v8::Local<iv8::Undefined> {
			// nb: Inline definition because of the finnicky `v8::MaybeLocal<T>` acceptor
			return v8::Undefined(isolate()).As<iv8::Undefined>();
		}

		// null
		auto operator()(null_tag tag, visit_holder visit, null subject) const -> v8::Local<iv8::Null>;

		auto operator()(null_tag tag, visit_holder visit, const auto& /*subject*/) const -> v8::Local<iv8::Null> {
			return (*this)(tag, visit, null{});
		}

		// boolean
		auto operator()(boolean_tag tag, visit_holder visit, bool subject) const -> v8::Local<v8::Boolean>;

		// number
		auto operator()(number_tag_of<double> tag, visit_holder visit, double subject) const -> v8::Local<iv8::Double>;
		auto operator()(number_tag_of<std::int32_t> tag, visit_holder visit, std::int32_t subject) const -> v8::Local<v8::Int32>;
		auto operator()(number_tag_of<std::uint32_t> tag, visit_holder visit, std::uint32_t subject) const -> v8::Local<v8::Uint32>;

		auto operator()(number_tag /*tag*/, visit_holder visit, auto&& subject) const -> v8::Local<v8::Number> {
			return (*this)(number_tag_of<double>{}, visit, double{std::forward<decltype(subject)>(subject)});
		}

		template <class Type>
		auto operator()(number_tag_of<Type> tag, visit_holder visit, Type subject) const -> v8::Local<tag_to_v8<number_tag_of<Type>>> {
			auto value = (*this)(tag, visit, std::int32_t{std::forward<decltype(subject)>(subject)});
			return v8::Local<v8::Int32>{value}.As<tag_to_v8<number_tag_of<Type>>>();
		}

		template <class Type>
		auto operator()(number_tag_of<Type> tag, visit_holder visit, auto&& subject) const -> v8::Local<tag_to_v8<number_tag_of<Type>>> {
			return (*this)(tag, visit, Type{std::forward<decltype(subject)>(subject)});
		}

		// string
		auto operator()(string_tag_of<char> tag, visit_holder visit, std::string_view subject) const
			-> js::referenceable_value<v8::Local<iv8::StringOneByte>>;
		auto operator()(string_tag_of<char8_t> tag, visit_holder visit, std::u8string_view subject) const
			-> js::referenceable_value<v8::Local<v8::String>>;
		auto operator()(string_tag_of<char16_t> tag, visit_holder visit, std::u16string_view subject) const
			-> js::referenceable_value<v8::Local<iv8::StringTwoByte>>;

		// externalized strings
		auto operator()(string_tag_of<char> tag, visit_holder visit, std::string&& subject) const
			-> js::referenceable_value<v8::Local<iv8::StringOneByte>>;
		auto operator()(string_tag_of<char16_t> tag, visit_holder visit, std::u16string&& subject) const
			-> js::referenceable_value<v8::Local<iv8::StringTwoByte>>;

		// forwarding strings
		auto operator()(string_tag /*tag*/, visit_holder visit, auto&& subject) const
			-> js::referenceable_value<v8::Local<v8::String>> {
			auto value = (*this)(string_tag_of<char16_t>{}, visit, std::u16string_view{std::forward<decltype(subject)>(subject)});
			return js::referenceable_value{v8::Local<v8::String>{*value}};
		}

		template <class Char>
		auto operator()(string_tag_of<Char> tag, visit_holder visit, std::convertible_to<std::basic_string_view<Char>> auto&& subject) const
			-> js::referenceable_value<v8::Local<tag_to_v8<string_tag_of<Char>>>> {
			return (*this)(tag, visit, std::basic_string_view<Char>{std::forward<decltype(subject)>(subject)});
		}

		template <class Char>
		auto operator()(string_tag_of<Char> tag, visit_holder visit, auto&& subject) const
			-> js::referenceable_value<v8::Local<tag_to_v8<string_tag_of<Char>>>> {
			return (*this)(tag, visit, std::basic_string<Char>{std::forward<decltype(subject)>(subject)});
		}

		// extras
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }

	private:
		v8::Isolate* isolate_;
};

// Generic acceptor for most values. These require a context lock.
struct accept_v8_value : accept_v8_primitive {
	public:
		using accept_type = accept_v8_primitive;
		using accept_target_type = v8::Local<v8::Value>;
		explicit accept_v8_value(auto* transfer, const context_lock_witness& lock) :
				accept_type{transfer, lock},
				context_{lock.context()} {}

		// accept all primitives
		using accept_type::operator();

		[[nodiscard]] auto witness() const -> context_lock_witness {
			auto isolate_lock = isolate_lock_witness::make_witness(isolate());
			return context_lock_witness::make_witness(isolate_lock, context_);
		}

		// bigint (why does `NewFromWords` need a context?)
		auto operator()(bigint_tag_of<std::int64_t> tag, visit_holder visit, std::int64_t subject) const
			-> js::referenceable_value<v8::Local<iv8::BigInt64>>;
		auto operator()(bigint_tag_of<std::uint64_t> tag, visit_holder visit, std::uint64_t subject) const
			-> js::referenceable_value<v8::Local<iv8::BigIntU64>>;
		auto operator()(bigint_tag_of<js::bigint> tag, visit_holder visit, const js::bigint& subject) const
			-> js::referenceable_value<v8::Local<iv8::BigIntWords>>;
		auto operator()(bigint_tag_of<js::bigint> tag, visit_holder visit, js::bigint&& subject) const
			-> js::referenceable_value<v8::Local<iv8::BigIntWords>>;

		auto operator()(bigint_tag /*tag*/, visit_holder visit, auto&& subject) const
			-> js::referenceable_value<v8::Local<v8::BigInt>> {
			auto value = (*this)(bigint_tag_of<js::bigint>{}, visit, js::bigint{std::forward<decltype(subject)>(subject)});
			return js::referenceable_value{v8::Local<v8::BigInt>{*value}};
		}

		template <class Type>
		auto operator()(bigint_tag_of<Type> tag, visit_holder visit, auto&& subject) const
			-> js::referenceable_value<v8::Local<tag_to_v8<bigint_tag_of<Type>>>> {
			return (*this)(tag, visit, Type{std::forward<decltype(subject)>(subject)});
		}

		// date
		auto operator()(date_tag tag, visit_holder /*visit*/, js_clock::time_point subject) const
			-> js::referenceable_value<v8::Local<v8::Date>>;

		// error
		auto operator()(error_tag tag, visit_holder visit, const js::error_value& subject) const
			-> js::referenceable_value<v8::Local<v8::Object>>;

		auto operator()(error_tag tag, visit_holder visit, const auto& subject) const
			-> js::referenceable_value<v8::Local<v8::Object>> {
			return (*this)(tag, visit, js::error_value{subject});
		}

		// function instantiation
		template <class Function>
		auto operator()(this const auto& self, function_prototype_tag /*tag*/, visit_holder /*visit*/, js::free_function<Function> subject)
			-> v8::Local<iv8::Function> {
			auto [ function, length ] = make_free_function<decltype(self.witness())>(std::move(subject).callback);
			auto [ callback, data ] = make_callback_storage(self.witness(), std::move(function));
			auto fn = unmaybe(v8::Function::New(self.context_, callback, data, length, v8::ConstructorBehavior::kThrow));
			return v8::Local<v8::Function>{fn}.As<iv8::Function>();
		}

		// array
		auto operator()(this const auto& self, list_tag /*tag*/, auto& visit, auto&& subject)
			-> js::deferred_receiver<v8::Local<v8::Array>, decltype(self), decltype(visit), decltype(subject)> {
			if (util::thread_stack_bounds::get().remaining() < std::size_t{transfer_stack_floor}) {
				throw js::range_error{u"Maximum call stack size exceeded"};
			}
			return {
				v8::Array::New(self.isolate()),
				std::forward_as_tuple(self, visit, std::forward<decltype(subject)>(subject)),
				[](v8::Local<v8::Array> array, auto& self, auto& visit, auto /*&&*/ subject) -> void {
					auto&& range = util::into_range(std::forward<decltype(subject)>(subject));
					auto reserve = reserve_heap_for_range(range);
					for (auto&& [ key, value ] : std::forward<decltype(range)>(range)) {
						reserve();
						// nb: 'first' must run before 'second'
						auto name = visit.first(std::forward<decltype(key)>(key), self);
						auto item = visit.second(std::forward<decltype(value)>(value), self);
						unmaybe(array->Set(self.context_, name, item));
					}
				},
			};
		}

		// vectors
		auto operator()(this const auto& self, vector_tag /*tag*/, auto& visit, auto&& subject)
			-> js::deferred_receiver<v8::Local<v8::Array>, decltype(self), decltype(visit), decltype(subject)> {
			auto [... size ] = util::maybe_range_size(subject);
			return {
				v8::Array::New(self.isolate(), size...),
				std::forward_as_tuple(self, visit, std::forward<decltype(subject)>(subject)),
				[](v8::Local<v8::Array> array, auto& self, auto& visit, auto /*&&*/ subject) -> void {
					auto&& range = util::into_range(std::forward<decltype(subject)>(subject));
					auto reserve = reserve_heap_for_range(range);
					std::uint32_t ii = 0;
					for (auto&& element : std::forward<decltype(range)>(range)) {
						reserve();
						auto item = visit(std::forward<decltype(element)>(element), self);
						unmaybe(array->Set(self.context_, ii++, item));
					}
				},
			};
		}

		template <std::size_t Size>
		auto operator()(this const auto& self, tuple_tag<Size> /*tag*/, auto& visit, auto&& subject) -> v8::Local<v8::Array> {
			auto array = v8::Array::New(self.isolate(), Size);
			constexpr auto [... indices ] = util::sequence<Size>;
			(..., [ & ] -> void {
				auto element = visit(std::integral_constant<std::size_t, indices>{}, std::forward<decltype(subject)>(subject), self);
				unmaybe(array->Set(self.context_, indices, element));
			}());
			return array;
		}

		// object
		auto operator()(this const auto& self, dictionary_tag /*tag*/, auto& visit, auto&& subject)
			-> js::deferred_receiver<v8::Local<v8::Object>, decltype(self), decltype(visit), decltype(subject)> {
			if (util::thread_stack_bounds::get().remaining() < std::size_t{transfer_stack_floor}) {
				throw js::range_error{u"Maximum call stack size exceeded"};
			}
			return {
				v8::Object::New(self.isolate()),
				std::forward_as_tuple(self, visit, std::forward<decltype(subject)>(subject)),
				[](v8::Local<v8::Object> object, auto& self, auto& visit, auto /*&&*/ subject) -> void {
					auto&& range = util::into_range(std::forward<decltype(subject)>(subject));
					auto reserve = reserve_heap_for_range(range);
					for (auto&& [ key, value ] : std::forward<decltype(range)>(range)) {
						reserve();
						// nb: 'first' must run before 'second'
						auto name = visit.first(std::forward<decltype(key)>(key), self);
						auto item = visit.second(std::forward<decltype(value)>(value), self);
						unmaybe(object->Set(self.context_, name, item));
					}
				},
			};
		}

		// data blocks (array buffer, shared array buffer)
		auto operator()(array_buffer_tag tag, visit_holder visit, js::array_buffer subject) const
			-> js::referenceable_value<v8::Local<v8::ArrayBuffer>>;
		auto operator()(shared_array_buffer_tag tag, visit_holder visit, js::shared_array_buffer&& subject) const
			-> js::referenceable_value<v8::Local<v8::SharedArrayBuffer>>;
		auto operator()(shared_array_buffer_tag tag, visit_holder visit, const js::shared_array_buffer& subject) const
			-> js::referenceable_value<v8::Local<v8::SharedArrayBuffer>>;

		// array buffer views (typed arrays, data view)
		template <std::convertible_to<array_buffer_view_tag> Tag>
		auto operator()(this const auto& self, Tag /*tag*/, auto& visit, auto&& subject)
			-> js::referenceable_value<v8::Local<tag_to_v8<Tag>>> {
			using v8_type = tag_to_v8<Tag>;
			auto byte_offset = subject.byte_offset();
			auto length = subject.size();
			auto buffer = visit(std::forward<decltype(subject)>(subject).buffer(), self);
			auto make = util::overloaded{
				[ & ](this auto&, v8::Local<v8::ArrayBuffer> buffer) -> v8::Local<v8_type> {
					return v8_type::New(buffer, byte_offset, length);
				},
				[ & ](this auto&, v8::Local<v8::SharedArrayBuffer> buffer) -> v8::Local<v8_type> {
					return v8_type::New(buffer, byte_offset, length);
				},
				[](this auto& make, v8::Local<v8::Value> buffer) -> v8::Local<v8_type> {
					if (buffer->IsSharedArrayBuffer()) {
						return make(buffer.As<v8::SharedArrayBuffer>());
					} else {
						return make(buffer.As<v8::ArrayBuffer>());
					}
				},
			};
			return js::referenceable_value{make(buffer)};
		};

		// structs
		template <std::size_t Size>
		auto operator()(this const auto& self, struct_tag<Size> /*tag*/, auto& visit, auto&& subject) -> v8::Local<v8::Object> {
			auto object = v8::Object::New(self.isolate());
			self.template accept_entry_pair_struct<Size>(visit, object, std::forward<decltype(subject)>(subject));
			return object;
		}

		template <std::size_t Size>
		auto operator()(this const auto& self, tuple_tag<Size, dictionary_tag> /*tag*/, auto& visit, auto&& subject) -> v8::Local<v8::Object> {
			auto object = v8::Object::New(self.isolate());
			self.template accept_entry_pair_struct<Size>(visit, object, std::forward<decltype(subject)>(subject));
			return object;
		}

		template <std::size_t Size>
		auto accept_entry_pair_struct(this const auto& self, auto& visit, v8::Local<v8::Object> target, auto&& subject) -> void {
			constexpr auto [... indices ] = util::sequence<Size>;
			(..., [ & ] -> void {
				auto accept_entry = accept_entry_pair<decltype(self), decltype(self)>{self};
				auto entry = visit(std::integral_constant<std::size_t, indices>{}, std::forward<decltype(subject)>(subject), accept_entry);
				unmaybe(target->Set(self.context_, entry.first, entry.second));
			}());
		}

	private:
		v8::Local<v8::Context> context_;
};

// `accept_v8_value` subclass, implementing specialized acceptor with lock type.
template <class Lock>
struct accept_v8_value_with;

template <>
struct accept_v8_value_with<context_lock_witness> : accept_v8_value {
		using accept_v8_value::accept_v8_value;
};

template <class Lock>
struct accept_v8_value_with : accept_v8_value {
	public:
		accept_v8_value_with(auto* transfer, const Lock& lock) :
				accept_v8_value{transfer, lock},
				lock_{lock} {}

		// NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
		[[nodiscard]] auto witness() const -> const Lock& { return lock_; }

	private:
		std::reference_wrapper<const Lock> lock_;
};

// `accept_v8_value_with` which also accepts host objects, through an `acceptor_delegate_of`
template <class Lock, class Delegate>
struct accept_v8_value_delegate : accept_v8_value_with<Lock> {
	public:
		accept_v8_value_delegate(auto* transfer, const Lock& lock, Delegate delegate) :
				accept_v8_value_with<Lock>{transfer, lock},
				delegate_{std::move(delegate)} {}
		using accept_v8_value_with<Lock>::operator();

		// host object
		auto operator()(host_object_tag /*tag*/, visit_holder /*visit*/, auto&& subject) const -> js::referenceable_value<v8::Local<v8::Object>> {
			if (auto instance = delegate_(std::forward<decltype(subject)>(subject), this->witness())) {
				return js::referenceable_value{*instance};
			} else {
				throw std::logic_error{"Unsupported host object"};
			}
		}

	private:
		Delegate delegate_;
};

// Acceptor with template environment, specialized with lock type
template <class Meta, class Lock>
struct accept_v8_template_with : accept_value_with<Meta, accept_as<v8::Local<v8::Value>, accept_v8_primitive>> {
	private:
		using primitive_accept_type = accept_value_with<Meta, accept_as<v8::Local<v8::Value>, accept_v8_primitive>>;
		using entry_accept_type = accept_value_with<Meta, accept_as<v8::Local<v8::Template>, accept_v8_template_with>>;

	public:
		explicit accept_v8_template_with(auto* transfer, const Lock& lock) :
				primitive_accept_type{transfer, lock},
				lock_{lock} {}

		// cast primitive to prototype
		template <std::convertible_to<primitive_tag> Tag>
		auto operator()(Tag tag, auto& visit, auto&& subject) const -> v8::Local<v8::Template>
			// refuse on bigint, which requires a context for some reason.
			requires(!std::convertible_to<Tag, bigint_tag>) {
			const primitive_accept_type& accept = *this;
			auto value = v8::Local<v8::Value>{accept(tag, visit, std::forward<decltype(subject)>(subject))};
			// nb: We are smuggling a `v8::Primitive` as a `v8::Template`
			return std::bit_cast<v8::Local<v8::Template>>(value);
		}

		// object
		auto operator()(this const auto& self, dictionary_tag /*tag*/, auto& visit, auto&& subject) -> v8::Local<v8::ObjectTemplate> {
			static_assert(false, "unused");
			auto object = v8::ObjectTemplate::New(self.isolate());
			const entry_accept_type& accept_entry = self;
			for (auto&& [ key, value ] : util::into_range(std::forward<decltype(subject)>(subject))) {
				// nb: 'first' must run before 'second'
				auto name = visit.first(std::forward<decltype(key)>(key), accept_entry);
				auto item = visit.second(std::forward<decltype(value)>(value), accept_entry);
				object->Set(name.template As<v8::Name>(), item);
			}
			return object;
		}

		// tuple of entries
		template <std::size_t Size>
		auto operator()(this const auto& self, tuple_tag<Size, dictionary_tag> /*tag*/, auto& visit, auto&& subject) -> v8::Local<v8::ObjectTemplate> {
			auto object = v8::ObjectTemplate::New(self.isolate());
			const entry_accept_type& accept_entry = self;
			const auto define = util::overloaded{
				// An accessor is a pair of function templates, which a single `accept` has no way to express
				[ & ]<class Get, class Set>(auto index, const js::static_accessor<Get, Set>& /*accessor*/) -> void {
					auto accept_entries = js::accept_entry_pair<const entry_accept_type&, accept_accessor>{accept_entry};
					auto [ name, accessor ] = visit(index, std::forward<decltype(subject)>(subject), accept_entries);
					auto [ get, set ] = accessor;
					object->SetAccessorProperty(name.template As<v8::Name>(), get, set);
				},
				[ & ](auto index, const auto& /*value*/) -> void {
					auto accept_entries = js::accept_entry_pair<const entry_accept_type&, const entry_accept_type&>{accept_entry};
					auto [ name, item ] = visit(index, std::forward<decltype(subject)>(subject), accept_entries);
					object->Set(name.template As<v8::Name>(), item);
				},
			};
			constexpr auto [... indices ] = util::sequence<Size>;
			(..., define(std::integral_constant<std::size_t, indices>{}, std::get<indices>(subject).second));
			return object;
		}

		// function template
		template <class Function>
		auto operator()(function_prototype_tag /*tag*/, visit_holder /*visit*/, js::free_function<Function> subject) const -> v8::Local<v8::FunctionTemplate> {
			return make_function_template(std::move(subject).callback);
		}

		// class template, cached by the host
		template <class Type>
		auto operator()(class_tag_of<Type> /*tag*/, visit_holder /*visit*/, const auto& /*class_template*/) const -> v8::Local<v8::FunctionTemplate> {
			const auto& lock = lock_.get();
			static_assert(requires { Type::class_template(lock); }, "No class template storage for this lock");
			return Type::class_template(lock);
		}

		// existing primitives, as they are
		template <std::convertible_to<primitive_tag> Tag>
		auto operator()(Tag /*tag*/, auto& /*visit*/, value_of<Tag> subject) const -> v8::Local<v8::Template> {
			// nb: We are smuggling a `v8::Primitive` as a `v8::Template`
			return std::bit_cast<v8::Local<v8::Template>>(v8::Local<v8::Value>{subject});
		}

		// templates, as they are
		auto operator()(object_prototype_tag /*tag*/, visit_holder /*visit*/, v8::Local<v8::ObjectTemplate> subject) const -> v8::Local<v8::ObjectTemplate> {
			return subject;
		}

		auto operator()(function_prototype_tag /*tag*/, visit_holder /*visit*/, v8::Local<v8::FunctionTemplate> subject) const -> v8::Local<v8::FunctionTemplate> {
			return subject;
		}

	private:
		// Entry acceptor for `static_accessor`
		struct accept_accessor {
				using accept_target_type = std::array<v8::Local<v8::FunctionTemplate>, 2>;
				explicit accept_accessor(const accept_v8_template_with& accept) : accept_{accept} {}

				template <class Get, class Set>
				auto operator()(accessor_prototype_tag /*tag*/, visit_holder /*visit*/, const js::static_accessor<Get, Set>& accessor) const -> accept_target_type {
					const auto make_setter = util::overloaded{
						[](std::nullptr_t /*set*/) -> v8::Local<v8::FunctionTemplate> { return {}; },
						[ & ](const auto& set) -> v8::Local<v8::FunctionTemplate> { return accept_.get().make_function_template(set); },
					};
					return std::array{accept_.get().make_function_template(accessor.get), make_setter(accessor.set)};
				}

			private:
				std::reference_wrapper<const accept_v8_template_with> accept_;
		};

		// Non-constructor function template of a free function callback
		auto make_function_template(auto callback) const -> v8::Local<v8::FunctionTemplate> {
			auto [ function, length ] = make_free_function<Lock>(std::move(callback));
			auto [ function_callback, data ] = make_callback_storage(lock_.get(), std::move(function));
			return v8::FunctionTemplate::New(lock_.get().isolate(), function_callback, data, v8::Local<v8::Signature>{}, length, v8::ConstructorBehavior::kThrow);
		}

		std::reference_wrapper<const Lock> lock_;
};

// Top-level template acceptor
template <class Meta, class Lock>
struct accept_v8_template : accept_value_with<Meta, accept_as<v8::Local<v8::Template>, accept_v8_template_with<Meta, Lock>>> {
	private:
		using accept_type = accept_value_with<Meta, accept_as<v8::Local<v8::Template>, accept_v8_template_with<Meta, Lock>>>;

	public:
		using accept_type::accept_type;
		using accept_v8_template_with<Meta, Lock>::operator();
};

// object key lookup (struct_template, etc)
template <class Meta, auto Key, class Type>
struct accept_v8_property_value {
	public:
		explicit constexpr accept_v8_property_value(auto* transfer) :
				first{transfer},
				second{transfer} {}

		auto operator()(dictionary_tag /*tag*/, auto& visit, const auto& subject) const -> Type {
			if (auto local = first(std::type_identity<void>{}, visit.first); subject.has(local)) {
				return visit.second(subject.get(local), second);
			} else {
				return second(undefined_in_tag{}, visit.second, undefined{});
			}
		}

	private:
		mutable visit_key_literal<Key, v8::Local<v8::Object>> first;
		accept_value<Meta, Type> second;
};

// Forward `value_of<T>`
template <class Tag>
struct accept_v8_value_of {
	public:
		explicit accept_v8_value_of(auto* /*transfer*/) {}

		auto operator()(Tag /*tag*/, visit_holder /*visit*/, value_of<Tag> subject) const -> value_of<Tag> {
			return subject;
		}

		consteval static auto accept_tags_of() { return std::tuple{Tag{}}; }
		consteval static auto types(auto /*recursive*/) { return util::type_pack{}; }
};

// `return_into(...)`
struct return_into_marker {};

export auto return_into(auto& env, v8::ReturnValue<v8::Value> return_value, auto value) -> void {
	std::ignore = js::transfer_in_strict<return_into_marker>(std::move(value), env, return_value);
}

export template <class Type>
auto return_into(auto& /*env*/, v8::ReturnValue<v8::Value> return_value, js::forward<v8::Local<Type>> value) -> void {
	return_value.Set(*value);
}

template <class Meta, class Lock>
struct accept_v8_return_into {
	private:
		using value_accept_type = accept_v8_value_with<Lock>;
		using accept_type = accept_value_with<Meta, value_accept_type>;
		using value_type = v8::ReturnValue<v8::Value>;

	public:
		using accept_target_type = return_into_marker;
		accept_v8_return_into(auto* transfer, const auto& lock, value_type return_value) :
				accept_{transfer, lock},
				return_value_{return_value} {}

		auto operator()(boolean_tag /*tag*/, visit_holder /*visit*/, const auto& subject) const -> return_into_marker {
			return_value_.Set(bool{subject});
			return {};
		}

		template <class Type>
		auto operator()(number_tag_of<Type> /*tag*/, visit_holder /*visit*/, const auto& subject) const -> return_into_marker {
			return_value_.Set(Type{subject});
			return {};
		}

		auto operator()(null_tag /*tag*/, visit_holder /*visit*/, const auto& /*subject*/) const -> return_into_marker {
			return_value_.SetNull();
			return {};
		}

		auto operator()(undefined_tag /*tag*/, visit_holder /*visit*/, const auto& /*subject*/) const -> return_into_marker {
			return_value_.SetUndefined();
			return {};
		}

		template <class Tag>
		auto operator()(Tag tag, auto& visit, auto&& subject) const -> return_into_marker
			requires(!std::same_as<Tag, boolean_tag> || std::same_as<Tag, null_tag> || std::same_as<Tag, undefined_tag> || std::convertible_to<Tag, number_tag>) {
			static_assert(std::invocable<const value_accept_type&, Tag, decltype(visit), decltype(subject)>);
			return_value_.Set(accept_(tag, visit, std::forward<decltype(subject)>(subject)));
			return {};
		}

		consteval static auto types(auto recursive) { return accept_type::types(recursive); }

	private:
		accept_type accept_;
		mutable value_type return_value_;
};

// `object_assign(value, ...)`
struct object_assign_marker {};

export auto object_assign(auto& env, v8::Local<v8::Object> object, auto source) -> void {
	std::ignore = js::transfer_in_strict<object_assign_marker>(std::move(source), env, object);
}

template <class Meta, class Lock>
struct accept_v8_object_assign {
	private:
		using accept_type = accept_value_with<Meta, accept_v8_value_with<Lock>>;

	public:
		using accept_target_type = object_assign_marker;
		accept_v8_object_assign(auto* transfer, const auto& lock, v8::Local<v8::Object> object) :
				accept_{transfer, lock},
				object_{object} {}

		template <std::size_t Size>
		auto operator()(this const auto& self, tuple_tag<Size> /*tag*/, auto& visit, auto&& subject) -> iv8::object_assign_marker {
			self.accept_.template accept_entry_pair_struct<Size>(visit, self.object_, std::forward<decltype(subject)>(subject));
			return {};
		}

		consteval static auto types(auto recursive) { return accept_type::types(recursive); }

	private:
		accept_type accept_;
		v8::Local<v8::Object> object_;
};

} // namespace js::iv8

namespace js {

template <class Type>
struct accept_property_subject<v8::Local<Type>> : std::type_identity<v8::Local<v8::Object>> {};

// primitives
template <class Meta, std::convertible_to<v8::Primitive> Type>
struct accept<Meta, v8::Local<Type>> : iv8::accept_v8_primitive {
		using accept_v8_primitive::accept_v8_primitive;
};

template <std::convertible_to<v8::Primitive> Type, class Lock>
struct select_accept<v8::Local<Type>, Lock> : select_default_accept {
		using target_type = v8::Local<Type>;
};

// values
template <class Type, class Lock>
struct select_accept<v8::Local<Type>, Lock> {
		using target_type = v8::Local<Type>;
		template <class Meta, class Target>
		using accept = accept_as<v8::Local<Type>, iv8::accept_v8_value_with<Lock>>;
};

// An `acceptor_delegate_of` passed along with the lock selects the delegate acceptor
template <class Type, class Lock, acceptor_delegate_type Delegate>
struct select_accept<v8::Local<Type>, Lock, Delegate> {
		using target_type = v8::Local<Type>;
		template <class Meta, class Target>
		using accept = accept_as<v8::Local<Type>, iv8::accept_v8_value_delegate<Lock, Delegate>>;
};

// forward `value_of<T>`
template <class Meta, class Tag>
struct accept<Meta, iv8::value_of<Tag>> : iv8::accept_v8_value_of<Tag> {
		using iv8::accept_v8_value_of<Tag>::accept_v8_value_of;
};

// templates
template <std::convertible_to<v8::Template> Type, class Lock>
struct select_accept<v8::Local<Type>, Lock> {
		using target_type = v8::Local<Type>;
		template <class Meta, class Target>
		using accept = accept_as<v8::Local<Type>, iv8::accept_v8_template<Meta, Lock>>;
};

// A `MaybeLocal` also accepts `undefined`, similar to `std::optional`.
template <class Meta, class Type>
struct accept<Meta, v8::MaybeLocal<Type>> : accept<Meta, v8::Local<Type>> {
		using accept_type = accept<Meta, v8::Local<Type>>;
		using accept_type::accept_type;

		using accept_type::operator();

		// `requires true` used as a tiebreaker for the regular `v8::Local<v8::Value>` acceptor above.
		// There seems to be some disagreement about whether or not the specification is ambiguous in
		// this matter.
		// https://gcc.gnu.org/bugzilla/show_bug.cgi?id=119859
		auto operator()(undefined_tag /*tag*/, visit_holder /*visit*/, const auto& /*subject*/) const -> v8::MaybeLocal<Type>
			requires true {
			return {};
		}
};

// object key lookup (struct_template, etc)
template <class Meta, auto Key, class Type>
struct accept_property_value<Meta, Key, Type, v8::Local<v8::Object>> : iv8::accept_v8_property_value<Meta, Key, Type> {
		using iv8::accept_v8_property_value<Meta, Key, Type>::accept_v8_property_value;
};

// return_into
template <>
struct accept_property_subject<iv8::return_into_marker> : accept_property_subject<v8::Local<v8::Value>> {};

template <class Lock>
struct select_accept<iv8::return_into_marker, Lock, v8::ReturnValue<v8::Value>> {
		using target_type = iv8::return_into_marker;
		template <class Meta, class Target>
		using accept = iv8::accept_v8_return_into<Meta, Lock>;
};

// object_assign
template <class Lock>
struct select_accept<iv8::object_assign_marker, Lock, v8::Local<v8::Object>> {
		using target_type = iv8::object_assign_marker;
		template <class Meta, class Target>
		using accept = iv8::accept_v8_object_assign<Meta, Lock>;
};

} // namespace js
