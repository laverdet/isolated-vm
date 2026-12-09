export module backend_napi_v8:utility;
import :environment;
import auto_js;
import napi_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {
using namespace js;

// `structuredClone`-style transfer options
struct transfer_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		std::optional<js::napi::value_of<js::list_tag>> transfer;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"transfer">, &transfer_options::transfer},
		};
};

// Wrapper for results from a function which could throw on user-supplied conditions
template <class Expected>
struct normal_completion_record {
	public:
		explicit normal_completion_record(Expected result) : result_{std::move(result)} {}

		[[nodiscard]] auto value() && -> Expected { return std::move(result_); }

		constexpr static auto variant = js::discriminated_alternative{util::str<"complete">, std::cw<true>};
		constexpr static auto struct_template = js::struct_template{
			js::struct_accessor{util::str<"result">, std::cw<&normal_completion_record::value>},
		};

	private:
		Expected result_;
};

struct throw_completion_record {
	public:
		explicit throw_completion_record(js::error_value error) : error_{std::move(error)} {}
		[[nodiscard]] auto error() && -> js::error_value { return std::move(error_); }

		constexpr static auto variant = js::discriminated_alternative{util::str<"complete">, std::cw<false>};
		constexpr static auto struct_template = js::struct_template{
			js::struct_accessor{util::str<"error">, std::cw<&throw_completion_record::error>},
		};

	private:
		js::error_value error_;
};

template <class Expected>
using completion_record = std::expected<normal_completion_record<Expected>, throw_completion_record>;

// Wraps a `std::expected` operation result into a `completion_record`
template <class Expected>
auto make_completion_record(std::expected<Expected, js::error_value> result) -> completion_record<Expected> {
	return completion_record<Expected>{std::move(result)};
}

// Code unit order of utf16 or latin1 strings, as predicates
auto string_equal(const js::string_t& left, const js::string_t& right) -> bool;
auto string_less(const js::string_t& left, const js::string_t& right) -> bool;

} // namespace backend_napi_v8
