export module backend_napi_v8:snapshot;
import :agent;
import :environment;
import :module_;
import auto_js;
import napi_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {

// `SnapshotCreator.createSnapshot()` options
struct create_snapshot_options {
		std::vector<js::tagged_external<module_handle>> entrypoints;
		module_handle_link_record link_record;
		std::vector<std::u16string> names;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"entrypoints">, &create_snapshot_options::entrypoints},
			js::struct_member{util::str<"linkRecord">, &create_snapshot_options::link_record},
			js::struct_member{util::str<"names">, &create_snapshot_options::names},
		};
};

// Stripped-down agent which compiles modules into a startup snapshot
export class snapshot_handle_value {
	public:
		using transfer_type = js::tagged_external<snapshot_handle_value>;
		explicit snapshot_handle_value(std::shared_ptr<js::iv8::isolated::snapshot_agent_storage> snapshot) : storage_{std::move(snapshot)} {}
		~snapshot_handle_value();

		auto compile_module(const environment::lock& lock, js::string_t source_text, compile_module_options options) -> forward_promise_type;
		auto create_snapshot(const environment::lock& lock, create_snapshot_options options) -> forward_promise_type;
		auto dispose_async(const environment::lock& lock) -> forward_promise_type;
		auto instantiate_runtime(const environment::lock& lock) -> forward_promise_type;
		auto snapshot_modules(const environment::lock& lock) -> forward_promise_type;
		static auto create(const environment::lock& lock, std::optional<snapshot_options> cold) -> forward_promise_type;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<snapshot_handle_value>>;

	private:
		std::shared_ptr<js::iv8::isolated::snapshot_agent_storage> storage_;
};

} // namespace backend_napi_v8
