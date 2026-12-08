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

// `[ name, module ]`, from `snapshotModules()` of a realm or snapshot creator
export using snapshot_module_type = std::tuple<std::u16string, js::iv8::shared_remote<js::iv8::module_record>>;

// Claims the entrypoints recorded in `lock.context()`, see `claim_snapshot_modules`
export auto claim_snapshot_module_records(const auto& lock) -> std::expected<std::vector<snapshot_module_type>, js::error_value> {
	auto entries = js::iv8::isolated::claim_snapshot_modules(lock.context());
	if (!entries) {
		return std::unexpected{js::error_value{js::runtime_error{u"Snapshot modules are not available"}}};
	}
	return std::vector{
		std::from_range,
		*entries | std::views::transform([ & ](js::iv8::isolated::snapshot_module_entry entry) -> snapshot_module_type {
			auto [ module, name ] = entry;
			return {js::transfer_out_strict<std::u16string>(name, lock), make_shared_remote(lock, module)};
		}),
	};
}

// `make_promise` result handler for `claim_snapshot_module_records`
export auto snapshot_modules_result(const environment::lock& lock, std::vector<snapshot_module_type> records) {
	return js::tagged_range_of{
		js::vector_tag{},
		std::views::as_rvalue(std::move(records)) |
			std::views::transform([ &lock ](snapshot_module_type record) -> auto {
				auto [ name, module ] = std::move(record);
				auto module_value = js::forward{module_handle::class_template(lock)->construct(lock, std::move(module), name)};
				return std::tuple{std::move(name), module_value};
			}),
	};
}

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
