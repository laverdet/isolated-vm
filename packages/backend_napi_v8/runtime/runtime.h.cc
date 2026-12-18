export module backend_napi_v8:runtime;
import :lock;
import auto_js;
import std;
import v8_js;

namespace backend_napi_v8 {

// Opaque record returned by the runtime `transfer` function. It is unwrapped by `match` when the
// value leaves the isolate.
class transfer_record {
	private:
		using external_type = js::iv8::tagged_external<transfer_record>;

	public:
		transfer_record(v8::Isolate* isolate, v8::Local<v8::Value> subject, std::optional<js::iv8::value_of<js::list_tag>> transfer);

		// Wraps a value & its transfer list into an opaque external
		static auto make(
			const realm_scope& lock,
			v8::Local<v8::Value> subject,
			std::optional<js::iv8::value_of<js::list_tag>> transfer
		) -> v8::Local<v8::Value>;

		// Matches an opaque record, returning `nullptr` for any other value
		static auto match(v8::Local<v8::Value> value) -> transfer_record*;

		[[nodiscard]] auto subject(js::iv8::isolate_lock_witness lock) const -> v8::Local<v8::Value>;
		[[nodiscard]] auto transfer(js::iv8::context_lock_witness lock) const -> js::iv8::value_of<js::list_tag>;

	private:
		v8::Global<v8::Value> subject_;
		v8::Global<v8::Array> transfer_;
};

// Per-realm handler for rejected promises
class unhandled_rejection_handler {
	public:
		static auto get(js::iv8::context_lock_witness lock) -> js::forward<v8::Local<v8::Value>>;
		static auto set(js::iv8::context_lock_witness lock, std::optional<js::forward<v8::Local<js::iv8::Function>>> handler) -> void;
		static auto report(js::iv8::isolate_lock_witness lock, v8::Local<v8::Context> context, v8::Local<v8::Promise> promise) noexcept -> void;
};

// Per-realm handler for unhandled exceptions
class uncaught_exception_handler {
	public:
		static auto get(js::iv8::context_lock_witness lock) -> js::forward<v8::Local<v8::Value>>;
		static auto set(js::iv8::context_lock_witness lock, std::optional<js::forward<v8::Local<js::iv8::Function>>> handler) -> void;
		static auto report(v8::Local<v8::Message> message, v8::Local<v8::Value> error) -> void;
};

// `isolated-vm:runtime` module, by convention. See: `agent.instantiateRuntime()`
class runtime_interface {
	public:
		explicit runtime_interface(std::monostate /*nothing*/, const agent_lock& lock);
		auto instantiate(const agent_lock& lock) -> v8::Local<js::iv8::module_record>;

		static auto instantiate_for_snapshot(const js::iv8::isolated::platform_isolate_lock& lock) -> v8::Local<js::iv8::module_record>;
		static auto snapshot_external_references() -> const js::iv8::isolated::external_references&;

	private:
		js::iv8::unique_remote<v8::ObjectTemplate> exports_;
};

} // namespace backend_napi_v8
