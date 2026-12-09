export module napi_js:function;
import :lock;
import :primitive;
import std;

namespace js::napi {

class local_for_function : public local_next<function_tag> {
	public:
		template <class Result = undefined>
		auto apply(const auto& lock, auto&& args) -> Result;

		template <class Result = undefined>
		auto call(const auto& lock, auto&&... args) -> Result;

		// Invoke with arguments which were already transferred
		auto invoke(environment_lock_witness lock, std::span<napi_value> args) -> napi_value;

		template <class Environment>
		auto invoke_async(
			const environment_lock_witness_of<Environment>& lock,
			local_of<vector_tag> args,
			local_of<function_tag> resolve,
			local_of<function_tag> reject
		) -> void;

		template <class Environment>
		static auto make(const environment_lock_witness_of<Environment>& lock, auto function) -> local_of<function_tag>;
};

} // namespace js::napi
