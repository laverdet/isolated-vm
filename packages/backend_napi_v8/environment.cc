module backend_napi_v8;
import :environment;
import :native_module;
using namespace js;

namespace backend_napi_v8 {

environment::environment(napi_env env) :
		napi::environment{env},
		cluster_{
			std::function_ref{std::cw<&environment::collect_orphans>, *this},
			napi::available_parallelism(),
		} {}

auto environment::collect_orphans() -> void {
	// nb: If an agent is disposed while there is no work then the destructor will run directly in the
	// nodejs thread. In that case the destructor `join`'s with its terminating foreground thread, the
	// happy case. If nodejs requests a dispose while the agent is working then it will hold the last
	// reference to its own scheduler. The cluster holds on to it, and it's joined with here. If the
	// scheduler has already closed then the cluster's destructor joins with it instead.
	scheduler()([ this ](napi_env /*env*/, napi_value /*nothing*/) -> void {
		cluster_.collect();
	});
}

} // namespace backend_napi_v8
