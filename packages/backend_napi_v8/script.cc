module backend_napi_v8;
import :environment;
import :lock;
import :realm;
import :runtime.zone;
import :transfer;
import :utility;
import auto_js;
import napi_js;
import std;
import util;
import v8_js;

namespace backend_napi_v8 {

auto script_handle::compile_script(const environment::lock& lock, agent_handle& agent, js::string_t code_string, compile_script_options options) -> forward_promise_type {
	using expected_type = std::expected<script_handle, js::error_value>;
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, expected_type script) -> auto {
			return make_completion_record(script.transform([ & ](script_handle& script) -> auto {
				return js::forward{script_handle::class_template(lock)->construct(lock, std::move(script))};
			}));
		}
	);
	agent.schedule(
		[](
			const agent_handle::lock& agent,
			auto resolver,
			js::string_t code_string,
			compile_script_options options
		) -> void {
			auto origin = std::move(options).origin.value_or(js::iv8::source_origin{});
			auto realm_lock = js::iv8::context_managed_lock{agent, agent->scratch_context()};
			auto maybe_script = invoke_completion_scope(realm_lock, [ & ] -> script_handle {
				auto script = iv8::unmaybe(js::iv8::script::compile(util::slice(realm_lock), std::move(code_string), std::move(origin)));
				return script_handle{make_shared_remote(realm_lock, script)};
			});
			if (maybe_script) {
				resolver(std::move(*maybe_script));
			}
		},
		std::move(resolver),
		std::move(code_string),
		std::move(options)
	);
	return js::forward{promise};
}

auto script_handle::run(const environment::lock& lock, realm_handle* realm, run_script_options options) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock, resolve_with_host_objects);
	if (realm == nullptr) {
		return js::forward{promise};
	}
	realm->agent().schedule(
		[ options = options,
			realm = realm->realm(),
			script_remote = script_ ](
			const agent_handle::lock& lock,
			auto resolver
		) -> void {
			auto realm_lock = js::iv8::context_managed_lock{lock, realm->deref(lock)};
			auto zone = zone_frame{realm_lock, options.timeout};
			iv8::recovery_frame::invoke([ & ] -> void {
				auto maybe_result = invoke_completion_scope(realm_lock, [ & ] -> auto {
					auto result = script_remote->deref(lock)->run(realm_lock);
					return transfer_from_agent<js::value_t>(realm_lock, result);
				});
				if (maybe_result) {
					resolver(make_completion_record(std::move(*maybe_result)));
					perform_microtask_checkpoint(realm_lock);
				}
			});
		},
		std::move(resolver)
	);
	return js::forward{promise};
}

auto script_handle::class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<script_handle>> {
	return lock->class_template(
		std::type_identity<script_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"Script">},
			js::class_method{util::str<"run">, std::cw<&script_handle::run>},
		}
	);
}

} // namespace backend_napi_v8
