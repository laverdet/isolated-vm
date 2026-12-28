export module backend_napi_v8:lock;
import std;
import v8_js;

namespace backend_napi_v8 {

export class agent_environment;
using agent_lock = js::iv8::isolated::agent_lock_of<agent_environment>;
using realm_scope = js::iv8::isolated::realm_scope_of<agent_environment>;

using remote_scope = js::iv8::isolated::platform_realm_scope;

// Embedder data slots
constexpr auto capability_bindings_context_slot = js::iv8::context_embedder_data_slot<v8::External>{1};
constexpr auto uncaught_exception_handler_context_slot = js::iv8::context_embedder_data_slot<v8::Value>{2};
constexpr auto unhandled_rejection_handler_context_slot = js::iv8::context_embedder_data_slot<v8::Value>{3};
constexpr auto dynamic_import_handler_context_slot = js::iv8::context_embedder_data_slot<v8::Value>{4};
constexpr auto context_embedder_data_slots = std::tuple{
	capability_bindings_context_slot,
	uncaught_exception_handler_context_slot,
	unhandled_rejection_handler_context_slot,
	dynamic_import_handler_context_slot,
};

// Like `js::iv8::invoke_externalized_error_scope`, but an operation which terminated the agent is
// reported as terminated even if another externalize error bubbles out.
export auto invoke_completion_scope(const auto& lock, const auto& operation) {
	auto result = js::iv8::invoke_externalized_error_scope(lock, operation);
	if (lock->executor().is_terminated()) {
		result.reset();
	}
	return result;
}

export auto perform_microtask_checkpoint(js::iv8::isolate_lock_witness lock) -> void {
	auto allow_js = v8::Isolate::AllowJavascriptExecutionScope{lock.isolate()};
	lock.isolate()->PerformMicrotaskCheckpoint();
}

} // namespace backend_napi_v8
