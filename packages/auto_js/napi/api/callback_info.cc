export module napi_js:api.callback_info;
import :api.invoke;
import auto_js;
import std;
import util;

namespace js::napi {

// Helper which reads arguments from napi invocation
export struct callback_info : util::non_copyable {
	public:
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
		callback_info(napi_env env, napi_callback_info info) :
				info_{info} {
			napi::invoke0(napi_get_cb_info, env, info, &count_, storage_.data(), &this_, &data_);
			if (count_ > storage_.size()) {
				constexpr auto message = std::string_view{"Too many arguments provided for a function call"};
				napi::invoke0(napi_throw_range_error, env, nullptr, message.data());
				count_ = 0;
			} else {
				++count_;
			}
		}

		[[nodiscard]] auto arguments() const -> std::span<const napi_value> { return std::span{storage_}.first(count_ - 1); }
		[[nodiscard]] auto data() const -> void* { return data_; }
		[[nodiscard]] auto new_target(napi_env env) const -> napi_value { return napi::invoke(napi_get_new_target, env, info_); }
		[[nodiscard]] auto this_arg() const -> napi_value { return this_; }
		explicit operator bool() const { return count_ != 0; }

	private:
		napi_callback_info info_;
		napi_value this_;
		std::array<napi_value, 16> storage_;
		std::size_t count_{storage_.size()};
		void* data_;
};

// Common declaration for `napi_type_tag` by type
export template <class Type>
constexpr auto type_tag_for = napi_type_tag{.lower = util::type_hash64<Type>, .upper = 0};

} // namespace js::napi
