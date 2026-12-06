module;
#include "auto_js/gcc_abi_tag.h"
export module backend_napi_v8:module_;
import :capability;
import :environment;
import :utility;
import napi_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {
export class module_handle;
export class realm_handle;

struct compile_module_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		std::optional<js::iv8::source_origin> origin;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"origin">, &compile_module_options::origin},
		};
};

struct evaluate_module_options : js::optional_constructible {
		using js::optional_constructible::optional_constructible;
		std::optional<forward_callback_type> on_evaluated;
		std::optional<double> timeout;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"onEvaluated">, &evaluate_module_options::on_evaluated},
			js::struct_member{util::str<"timeout">, &evaluate_module_options::timeout},
		};
};

struct create_capability_options {
		std::u16string origin;

		GCC_ABI_TAG constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"origin">, &create_capability_options::origin},
		};
};

using capability_type = std::variant<js::tagged_external<capability_handle>, std::u16string, std::string>;
using capability_interface_type = js::dictionary<js::dictionary_tag, js::string_t, capability_type>;

struct module_handle_link_record {
		std::vector<js::tagged_external<module_handle>> modules;
		std::vector<unsigned> payload;

		constexpr static auto struct_template = js::struct_template{
			js::struct_member{util::str<"modules">, &module_handle_link_record::modules},
			js::struct_member{util::str<"payload">, &module_handle_link_record::payload},
		};
};

struct remote_module_link_record {
		std::vector<js::iv8::shared_remote<js::iv8::module_record>> modules;
		std::vector<unsigned> payload;
};

export class module_handle {
	public:
		using transfer_type = js::tagged_external<module_handle>;
		explicit module_handle(
			js::iv8::shared_remote<js::iv8::module_record> module,
			std::optional<std::u16string> specifier = {},
			std::vector<js::iv8::module_request> requests = {}
		);

		[[nodiscard]] auto module_record() const -> auto& { return module_; }
		auto evaluate(const environment::lock& lock, realm_handle* realm, evaluate_module_options options) -> forward_promise_type;
		auto link(const environment::lock& lock, realm_handle* realm, module_handle_link_record link_record) -> forward_promise_type;
		auto requests(const environment::lock& lock) -> std::vector<js::iv8::module_request>;
		auto specifier(const environment::lock& lock) -> std::optional<std::u16string>;
		static auto class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<module_handle>>;
		template <class Scheduler>
		static auto compile(const environment::lock& lock, Scheduler& scheduler, js::string_t source_text, compile_module_options options) -> forward_promise_type;
		static auto create_capability(const environment::lock& lock, realm_handle& realm, capability_interface_type capability_interface, create_capability_options options) -> forward_promise_type;

	private:
		static auto compile_source(const remote_scope& lock, js::string_t source_text, compile_module_options options) -> module_handle;

		js::iv8::shared_remote<js::iv8::module_record> module_;
		std::optional<std::u16string> specifier_;
		std::vector<js::iv8::module_request> requests_;
};

// ---

template <class Scheduler>
auto module_handle::compile(
	const environment::lock& lock,
	Scheduler& scheduler,
	js::string_t source_text,
	compile_module_options options
) -> forward_promise_type {
	using expected_type = std::expected<module_handle, js::error_value>;
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, expected_type result) -> auto {
			return make_completion_record(result.transform([ & ](module_handle& module_) -> auto {
				return js::forward{class_template(lock)->construct(lock, std::move(module_))};
			}));
		}
	);
	scheduler.schedule(
		[](
			const Scheduler::lock& lock,
			auto resolver,
			js::string_t source_text,
			compile_module_options options
		) -> void {
			auto result = context_scope_operation(lock, lock->scratch_context(), [ & ](const remote_scope& lock) -> auto {
				return js::iv8::invoke_externalized_error_scope(lock, [ & ] -> module_handle {
					return compile_source(lock, std::move(source_text), std::move(options));
				});
			});
			// The snapshot agent can't be terminated
			if constexpr (requires { lock->executor(); }) {
				if (lock->executor().is_terminated()) {
					return;
				}
			}
			if (result) {
				resolver(std::move(*result));
			}
		},
		std::move(resolver),
		std::move(source_text),
		std::move(options)
	);
	return js::forward{promise};
}

} // namespace backend_napi_v8
