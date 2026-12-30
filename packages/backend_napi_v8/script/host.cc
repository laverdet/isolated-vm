module backend_napi_v8;
import :transfer;

namespace backend_napi_v8 {

host_script_handle::host_script_handle(agent_handle agent, const js::iv8::remote_handle_lock& lock, v8::Local<js::iv8::script> script, std::optional<bool> cached_data_rejected) :
		agent_{std::move(agent)},
		script_{js::iv8::make_shared_remote(lock, script)},
		cached_data_rejected_{cached_data_rejected} {}

auto host_script_handle::cached_data_rejected() const -> std::optional<bool> {
	return cached_data_rejected_;
}

auto host_script_handle::create_cached_data(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock, make_host_cached_data);
	agent_.schedule(
		[](
			const agent_handle::lock& lock,
			auto resolver,
			const js::iv8::shared_remote<js::iv8::script>& script
		) -> void {
			resolver(js::iv8::script::create_code_cache(lock, script->deref(lock)));
		},
		std::move(resolver),
		script_
	);
	return js::forward{promise};
}

auto host_script_handle::deref_in(const realm_scope& lock) const -> v8::Local<js::iv8::script> {
	check_agent(agent_, lock);
	return script_->deref(lock);
}

auto host_script_handle::compile_script(const environment::lock& lock, agent_handle& agent, js::string_t code_string, compile_script_options options) -> forward_promise_type {
	using expected_type = std::expected<host_script_handle, js::error_value>;
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, expected_type script) -> auto {
			return make_completion_record(script.transform([ & ](host_script_handle& script) -> auto {
				return js::forward{host_script_handle::class_template(lock)->construct(lock, std::move(script))};
			}));
		}
	);
	agent.schedule(
		[](
			const agent_handle::lock& lock,
			auto resolver,
			agent_handle agent,
			js::string_t code_string,
			compile_script_options options
		) -> void {
			auto origin = std::move(options).origin.value_or(js::iv8::source_origin{});
			auto realm_lock = js::iv8::context_managed_lock{lock, lock->scratch_context()};
			auto maybe_script = invoke_completion_scope(realm_lock, [ & ] -> host_script_handle {
				auto cached_data_rejected = std::optional<bool>{};
				auto script = iv8::unmaybe(js::iv8::script::compile(util::slice(realm_lock), std::move(code_string), std::move(origin), consume_cached_data(options.cached_data), cached_data_rejected));
				return host_script_handle{std::move(agent), realm_lock, script, cached_data_rejected};
			});
			if (maybe_script) {
				resolver(std::move(*maybe_script));
			}
		},
		std::move(resolver),
		agent,
		std::move(code_string),
		std::move(options)
	);
	return js::forward{promise};
}

auto host_script_handle::run(const environment::lock& lock, realm_handle* realm, run_script_options options) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock, resolve_with_host_objects);
	if (realm == nullptr) {
		return js::forward{promise};
	}
	check_agent(agent_, realm->agent());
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

auto host_script_handle::class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<host_script_handle>> {
	return lock->class_template(
		std::type_identity<host_script_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"Script">},
			js::class_getter{util::str<"cachedDataRejected">, std::cw<&host_script_handle::cached_data_rejected>},
			js::class_method{util::str<"createCachedData">, std::cw<&host_script_handle::create_cached_data>},
			js::class_method{util::str<"run">, std::cw<&host_script_handle::run>},
		}
	);
}

} // namespace backend_napi_v8
