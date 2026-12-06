module;
#include <v8_js/version.h>
export module v8_js:callback_storage;
import :external;
import :unmaybe;
import std;
import v8;

namespace js::iv8 {

// `FunctionCallbackInfo::Data()` is deprecated in favor of `DataV2()`, which returns `Local<Data>`
auto callback_data(const v8::FunctionCallbackInfo<v8::Value>& info) -> v8::Local<v8::Data> {
#if V8_HAS_CALLBACK_DATA_V2
	return info.DataV2();
#else
	return info.Data();
#endif
}

// Invoke the function with a `context_lock_witness` derived from the callback info.
template <class Lock, class Function>
struct callback_with_context_witness {
		auto operator()(Function& function, const v8::FunctionCallbackInfo<v8::Value>& info) const -> void {
			auto lock = std::remove_cvref_t<Lock>{context_lock_witness{info}};
			function(lock, info);
		}
};

// Returns a potentially stateful invocable with `v8::FunctionCallback`'s signature.
constexpr auto make_bound_callback =
	[]<class Lock, bool Nx>(
		std::type_identity<auto(Lock, const v8::FunctionCallbackInfo<v8::Value>&) noexcept(Nx)->void> /*signature*/,
		auto function
	) -> auto {
	return util::bind{callback_with_context_witness<Lock, decltype(function)>{}, std::move(function)};
};

// Bound stateless callback which can be referenced in a snapshot
template <class Callback>
constexpr auto stateless_callback = v8::FunctionCallback{[](const v8::FunctionCallbackInfo<v8::Value>& info) -> void {
	static_assert(std::is_trivially_copyable_v<Callback>);
	static_assert(std::is_empty_v<Callback>);
	auto invoke = Callback{};
	invoke(info);
}};

constexpr auto stateless_callback_of(auto function) -> v8::FunctionCallback {
	using signature_type = util::function_signature_t<decltype(function)>;
	using bound_type = decltype(make_bound_callback(std::type_identity<signature_type>{}, std::move(function)));
	return stateless_callback<bound_type>;
}

// Converts any invocable into a `v8::FunctionCallback` and `v8::Value` (data value). The data value
// may have an attached weak ref callback. This is structured a bit differently from the napi
// version, because in pure v8 it makes more sense to attach the "finalizer" to the function data
// value, instead of the function itself. Also, napi ensures that callback are invoked under the
// same thread, but we don't have the same assurance here.
auto make_callback_storage(const auto& lock, auto function) {
	using signature_type = util::function_signature_t<decltype(function)>;
	auto bound = make_bound_callback(std::type_identity<signature_type>{}, std::move(function));
	using bound_type = decltype(bound);
	if constexpr (std::is_trivially_copyable_v<bound_type>) {
		if constexpr (std::is_empty_v<bound_type>) {
			// Constant expression function of 0 size. No data needed at all!
			auto data = v8::Local<v8::Value>{};
			constexpr auto callback = stateless_callback<bound_type>;
			return std::tuple{callback, data};
		} else {
			if constexpr (sizeof(bound_type) <= sizeof(void*)) {
				// Trivial function which can fit inside a pointer. There is a v8 DCHECK on nullptr, so in
				// that case it falls through to the latin1 representation.
				if (auto* pointer = util::bit_padding_cast<void*>(bound); pointer != nullptr) {
					using external_type = untagged_external<void>;
					auto data = v8::Local<v8::Value>{external_type::make(lock, pointer)};
					constexpr auto callback = v8::FunctionCallback{[](const v8::FunctionCallbackInfo<v8::Value>& info) -> void {
						auto invoke = util::bit_truncation_cast<bound_type>(callback_data(info).As<external_type>()->value());
						invoke(info);
					}};
					return std::tuple{callback, data};
				}
			}
			// Trivial data-only function type. `Data()` is a latin1 string containing the function data.
			auto data =
				unmaybe(v8::String::NewFromOneByte(lock.isolate(), reinterpret_cast<const std::uint8_t*>(&bound), v8::NewStringType::kNormal, sizeof(bound)));
			constexpr auto callback = v8::FunctionCallback{[](const v8::FunctionCallbackInfo<v8::Value>& info) -> void {
				// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
				std::array<std::byte, sizeof(bound_type)> data;
				auto* isolate = info.GetIsolate();
				auto string = callback_data(info).As<v8::String>();
#if V8_HAS_STRING_WRITE
				string->WriteOneByte(isolate, 0, data.size(), reinterpret_cast<std::uint8_t*>(data.data()), v8::String::WriteFlags::kNone);
#else
				string->WriteOneByteV2(isolate, 0, data.size(), reinterpret_cast<std::uint8_t*>(data.data()), v8::String::WriteFlags::kNone);
#endif
				auto invoke = std::bit_cast<bound_type>(data);
				invoke(info);
			}};
			return std::tuple{callback, v8::Local<v8::Value>{data}};
		}
	} else {
		// Otherwise `Data()` is a collected external.
		using external_type = untagged_external<bound_type>;
		auto data = external_type::make_collected(lock, std::move(bound));
		constexpr auto callback = v8::FunctionCallback{[](const v8::FunctionCallbackInfo<v8::Value>& info) -> void {
			auto& invoke = *callback_data(info).As<external_type>()->value();
			invoke(info);
		}};
		return std::tuple{callback, data};
	}
}

} // namespace js::iv8
