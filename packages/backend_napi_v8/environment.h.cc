export module backend_napi_v8:environment;
import auto_js;
import napi_js;
import std;
import v8_js;
using namespace js;
using namespace std::string_view_literals;

namespace backend_napi_v8 {

// String literals used in this module
constexpr auto string_literals = std::tuple{
	"attributes"sv,
	"cachedData"sv,
	"capabilities"sv,
	"clock"sv,
	"column"sv,
	"complete"sv,
	"copy"sv,
	"entrypoints"sv,
	"epoch"sv,
	"error"sv,
	"externalMemory"sv,
	"get"sv,
	"heapSizeLimit"sv,
	"interval"sv,
	"line"sv,
	"linkRecord"sv,
	"location"sv,
	"mallocedMemory"sv,
	"memoryLimitBytes"sv,
	"message"sv,
	"modules"sv,
	"name"sv,
	"names"sv,
	"nativeModules"sv,
	"numberOfDetachedContexts"sv,
	"numberOfNativeContexts"sv,
	"onCatastrophicError"sv,
	"onEvaluated"sv,
	"origin"sv,
	"payload"sv,
	"peakMallocedMemory"sv,
	"randomSeed"sv,
	"result"sv,
	"snapshot"sv,
	"specifier"sv,
	"stack"sv,
	"suffix"sv,
	"timeout"sv,
	"totalAvailableSize"sv,
	"totalGlobalHandlesSize"sv,
	"totalHeapSize"sv,
	"totalHeapSizeExecutable"sv,
	"totalPhysicalSize"sv,
	"transfer"sv,
	"type"sv,
	"usedGlobalHandlesSize"sv,
	"usedHeapSize"sv,
	"warmup"sv,
};

// Storage for class templates
constexpr auto class_names = std::tuple{
	"Agent"sv,
	"Capability"sv,
	"CapabilityFunction"sv,
	"Module"sv,
	"NativeModule"sv,
	"Realm"sv,
	"Reference"sv,
	"Script"sv,
	"SnapshotCreator"sv,
};

// Instance of the `isolated-vm` module, once per nodejs environment.
export class environment
		: public napi::environment,
			public napi::string_table<string_literals>,
			public napi::class_template_references<class_names> {
	public:
		using lock = napi::environment_lock_witness_of<environment>;

		explicit environment(napi_env env);

		auto cluster() -> iv8::isolated::cluster& { return cluster_; }
		auto collect_orphans() -> void;

	private:
		iv8::isolated::cluster cluster_;
};

// Common types
using forward_callback_type = js::forward<js::napi::local_of<js::function_tag>>;
using forward_promise_type = js::forward<js::napi::local_of<js::promise_tag>>;

} // namespace backend_napi_v8
