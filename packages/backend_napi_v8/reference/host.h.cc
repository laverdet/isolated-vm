export module backend_napi_v8:reference.host;
import :agent_handle;
import :reference;
import :utility;

namespace backend_napi_v8 {

struct invoke_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		std::optional<js::napi::value_of<js::list_tag>> transfer;
		std::optional<double> timeout;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"transfer">, &invoke_options::transfer},
			js::struct_member{util::str<"timeout">, &invoke_options::timeout},
		};
};

// Host [nodejs] `Reference` class. This is also the transfer payload in either direction, since it
// names the agent which owns the value.
export class host_reference_handle : public reference_record {
	public:
		using transfer_type = js::tagged_external<host_reference_handle>;
		explicit host_reference_handle(js::undefined_tag tag) :
				reference_record{tag},
				agent_{nullptr} {}
		host_reference_handle(agent_handle agent, reference_record record) :
				reference_record{std::move(record)},
				agent_{typeof_ == js::typeof_kind::null || typeof_ == js::typeof_kind::undefined ? agent_handle{nullptr} : std::move(agent)} {}

		// Throws unless this reference may enter the locked agent
		auto check_agent(const realm_scope& lock) const -> void;

		auto copy(const environment::lock& lock) -> forward_promise_type;
		auto get(const environment::lock& lock, js::string_t name) -> forward_promise_type;
		auto set(const environment::lock& lock, js::string_t name, js::forward<js::napi::local_of<>> value_local) -> forward_promise_type;
		auto invoke(const environment::lock& lock, js::forward<js::napi::local_of<list_tag>> params_local, invoke_options options) -> forward_promise_type;

		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<host_reference_handle>>;

	private:
		agent_handle agent_;
};

} // namespace backend_napi_v8
