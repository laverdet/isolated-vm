export module napi_js:scheduler_callback;
import :api.napi_scheduler;
import :error;
import :lock;
import :remote;
import :value;
import auto_js;
import std;

namespace js::napi {

// Host callback invoked from any thread, node-style: `callback(error)` or `callback(null, values...)`.
// Invoking releases the scheduler, and a callback which is never invoked does not keep the host event
// loop alive.
export template <class Environment>
class scheduler_callback {
	public:
		using lock_type = environment_lock_witness_of<Environment>;

		scheduler_callback(const lock_type& lock, local_of<function_tag> callback) :
				scheduler_{lock->scheduler()},
				callback_{make_shared_remote(lock, callback)} {}

		auto operator()(auto&&... values) -> void { invoke(null{}, std::forward<decltype(values)>(values)...); }
		auto operator()(std::unexpect_t /*unexpect*/, auto&& error) -> void { invoke(std::forward<decltype(error)>(error)); }

	private:
		auto invoke(auto&&... args) -> void {
			auto scheduler = std::move(scheduler_);
			scheduler(
				[](napi_env env, napi_value /*nothing*/, const shared_remote<function_tag>& callback, auto&&... args) -> void {
					auto& environment = napi::environment::unsafe_get_environment_as<Environment>(env);
					auto lock = lock_type{environment_lock_witness::make_witness(environment), environment};
					invoke_uncaught_error_scope(lock, [ & ] -> void {
						callback->deref(lock)->call(lock, std::forward<decltype(args)>(args)...);
					});
				},
				std::move(callback_),
				std::forward<decltype(args)>(args)...
			);
		}

		napi_scheduler scheduler_;
		shared_remote<function_tag> callback_;
};

} // namespace js::napi
