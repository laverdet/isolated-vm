export module backend_napi_v8:agent_handle;
import :lock;
import :runtime;
import :zone;
import std;
import v8_js;
using namespace std::string_view_literals;

namespace backend_napi_v8 {

// Storage for class templates
constexpr inline auto runtime_class_names = std::tuple{
	"Compressor"sv,
	"Decompressor"sv,
	"Reference"sv,
	"StringReader"sv,
	"StringWriter"sv,
	"Zone"sv,
};

// This storage is managed by the external isolate, not napi.
class agent_environment : public js::iv8::class_template_references<runtime_class_names> {
	public:
		explicit agent_environment(const agent_lock& lock) :
				promise_rejection_tracker_{lock, std::cw<1>, std::cw<&unhandled_rejection_handler::report>} {}

		auto initialize(const agent_lock& lock) -> void {
			runtime_interface_.emplace(std::monostate{}, lock);
			lock.isolate()->SetPromiseHook(&zone_handle::promise_hook);
		}

		auto instantiate_runtime(const agent_lock& lock) -> auto {
			return runtime_interface_->instantiate(lock);
		}

		auto promise_rejection_tracker() -> auto& { return promise_rejection_tracker_; }

	private:
		std::optional<runtime_interface> runtime_interface_;
		js::iv8::promise_rejection_tracker promise_rejection_tracker_;
};

// Internal handle which eventually holds a weak reference to the isolate
using agent_handle = js::iv8::isolated::agent_handle_of<agent_environment>;

// `context_scope_operation` for a realm held by remote
auto realm_scope_operation(const agent_lock& lock, const js::iv8::shared_remote<v8::Context>& realm, auto operation) -> decltype(auto) {
	return context_scope_operation(lock, realm->deref(lock), std::move(operation));
}

// TODO: Creates a ton of shared remotes
auto get_context_shared_remote(const realm_scope& lock) -> js::iv8::shared_remote<v8::Context> {
	return js::iv8::make_shared_remote(lock, lock.context());
}

} // namespace backend_napi_v8
