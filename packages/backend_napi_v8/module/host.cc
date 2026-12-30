module backend_napi_v8;
import :environment;
import :lock;
import :realm;
import :runtime.zone;
import :transfer;
import :utility;
import std;

namespace backend_napi_v8 {

host_module_handle::host_module_handle(
	agent_handle agent,
	js::iv8::shared_remote<js::iv8::module_record> module,
	std::optional<std::u16string> specifier,
	std::vector<js::iv8::module_request> requests,
	std::optional<bool> cached_data_rejected
) :
		agent_{std::move(agent)},
		module_{std::move(module)},
		specifier_{std::move(specifier)},
		requests_{std::move(requests)},
		cached_data_rejected_{cached_data_rejected} {}

host_module_handle::host_module_handle(agent_handle agent, const realm_scope& lock, v8::Local<js::iv8::module_record> module) :
		host_module_handle{
			std::move(agent),
			js::iv8::make_shared_remote(lock, module),
			js::transfer_out<std::optional<std::u16string>>(module->GetResourceName(), lock),
			module->requests(lock),
		} {}

auto host_module_handle::deref_in(const realm_scope& lock) const -> v8::Local<js::iv8::module_record> {
	check_agent(agent_, lock);
	return module_->deref(lock);
}

auto host_module_handle::compile_source(const remote_scope& lock, agent_handle agent, js::string_t source_text, compile_module_options options) -> host_module_handle {
	auto origin = std::move(options).origin.value_or(js::iv8::source_origin{});
	auto specifier = origin.name;
	auto cached_data_rejected = std::optional<bool>{};
	auto module_record =
		iv8::unmaybe(js::iv8::module_record::compile(lock, std::move(source_text), std::move(origin), consume_cached_data(options.cached_data), cached_data_rejected));
	auto shared_module = make_shared_remote(lock, module_record);
	auto requests = module_record->requests(lock);
	return host_module_handle{std::move(agent), shared_module, std::move(specifier), std::move(requests), cached_data_rejected};
}

auto host_module_handle::cached_data_rejected() const -> std::optional<bool> {
	return cached_data_rejected_;
}

auto host_module_handle::create_cached_data(const environment::lock& lock) -> forward_promise_type {
	// A snapshot creator's modules have no agent to run this in
	if (!agent_) {
		throw js::runtime_error{u"Object does not belong to an agent"};
	}
	auto [ promise, resolver ] = make_promise(lock, make_host_cached_data);
	agent_.schedule(
		[](
			const agent_handle::lock& lock,
			auto resolver,
			const js::iv8::shared_remote<js::iv8::module_record>& module
		) -> void {
			auto module_record = module->deref(lock);
			if (module_record->IsSourceTextModule()) {
				resolver(module_record->create_code_cache(lock));
			} else {
				resolver.reject(js::error_value{js::type_error{u"Module has no source text"}});
			}
		},
		std::move(resolver),
		module_
	);
	return js::forward{promise};
}

auto host_module_handle::evaluate(const environment::lock& lock, realm_handle* realm, evaluate_module_options options) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock);
	if (realm == nullptr) {
		return js::forward{promise};
	}
	check_agent(agent_, realm->agent());
	// Optional `onEvaluated` callback
	auto on_evaluated = std::move(options).on_evaluated.transform([ & ](auto callback) -> auto {
		auto resolve =
			[ callback = js::napi::scheduler_callback{lock, *callback} ](
				js::iv8::module_record::expected_value_type completion
			) mutable -> void {
			if (completion) {
				callback();
			} else {
				callback(std::unexpect, std::move(completion).error());
			}
		};
		return resolve;
	});
	realm->agent().schedule(
		[ realm = realm->realm(),
			module_record = module_,
			timeout = options.timeout ](
			const agent_handle::lock& agent,
			auto resolver,
			auto on_evaluated
		) -> void {
			auto realm_lock = js::iv8::context_managed_lock{agent, realm->deref(agent)};
			auto zone = zone_frame{realm_lock, timeout};
			iv8::recovery_frame::invoke([ & ] -> void {
				auto maybe_result = invoke_completion_scope(realm_lock, [ & ] -> std::optional<bool> {
					if (module_record->deref(realm_lock)->evaluate(realm_lock, std::move(on_evaluated))) {
						return true;
					} else {
						return std::nullopt;
					}
				});
				if (maybe_result) {
					resolver.resolve(make_completion_record(std::move(*maybe_result)));
					perform_microtask_checkpoint(realm_lock);
				}
			});
		},
		std::move(resolver),
		std::move(on_evaluated)
	);
	return js::forward{promise};
}

// Deref `remote<v8::Module>` into `v8::Module`
auto deref_remote_link_record(js::iv8::isolate_lock_witness lock, remote_module_link_record&& link_record) -> js::iv8::module_link_record {
	return {
		.modules = std::vector{
			std::from_range,
			link_record.modules |
				std::views::transform([ & ](auto& remote_module) -> v8::Local<v8::Module> {
					return remote_module->deref(lock);
				}),
		},
		.payload = std::move(link_record).payload,
	};
};

auto host_module_handle::link(const environment::lock& lock, realm_handle* realm, module_handle_link_record link_record) -> forward_promise_type {
	auto scheduler = lock->scheduler();
	auto [ promise, resolver ] = make_promise(lock);
	if (realm == nullptr) {
		return js::forward{promise};
	}

	// Convert `host_module_handle` to `remote<v8::Module>`
	auto remote_link_record = remote_module_link_record{
		.modules = std::vector{
			std::from_range,
			link_record.modules |
				std::views::transform([ & ](auto& module) {
					check_agent(module->agent_, realm->agent());
					return module->module_;
				}),
		},
		.payload = std::move(link_record.payload),
	};

	// Schedule the link operation
	realm->agent().schedule(
		[](
			const agent_handle::lock& agent,
			auto resolver,
			const js::iv8::shared_remote<v8::Context>& realm,
			const js::iv8::shared_remote<js::iv8::module_record>& module,
			remote_module_link_record link_record
		) -> void {
			auto lock = js::iv8::context_managed_lock{agent, realm->deref(agent)};
			auto result = invoke_completion_scope(lock, [ & ] -> void {
				auto module_local = module->deref(lock);
				auto local_link_record = deref_remote_link_record(lock, std::move(link_record));
				module_local->link(lock, std::move(local_link_record));
			});
			// TODO: resolver should accept a `std::expected<T, E>`?
			if (result) {
				auto expected = *std::move(result);
				if (expected) {
					resolver.resolve(true);
				} else {
					resolver.reject(std::move(expected).error());
				}
			}
		},
		std::move(resolver),
		realm->realm(),
		module_,
		std::move(remote_link_record)
	);
	return js::forward{promise};
}

auto host_module_handle::requests() -> std::vector<js::iv8::module_request> {
	return requests_;
}

auto host_module_handle::specifier() -> std::optional<std::u16string> {
	return specifier_;
}

auto host_module_handle::class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<host_module_handle>> {
	return lock->class_template(
		std::type_identity<host_module_handle>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"Module">},
			js::class_method{util::str<"_link">, std::cw<&host_module_handle::link>},
			js::class_getter{util::str<"cachedDataRejected">, std::cw<&host_module_handle::cached_data_rejected>},
			js::class_method{util::str<"createCachedData">, std::cw<&host_module_handle::create_cached_data>},
			js::class_getter{util::str<"requests">, std::cw<&host_module_handle::requests>},
			js::class_getter{util::str<"specifier">, std::cw<&host_module_handle::specifier>},
			js::class_method{util::str<"evaluate">, std::cw<&host_module_handle::evaluate>},
		}
	);
}

} // namespace backend_napi_v8

// There is some spooky issue in clang v22.1.0 on macOS where if these templates are not explicitly
// instantiated in this file it causes bad codegen throughout the project. Like code totally
// unrelated to JS modules will throw vector out bounds exceptions, SIGBUS, asan violations. I tried
// disabling LTO, this is the only thing that seems to work.
[[maybe_unused]] constexpr auto template_workaround = [](const backend_napi_v8::realm_scope& lock, js::value_t value) -> void {
	std::ignore = js::transfer_in_strict<v8::Local<v8::Value>>(std::move(value), lock, backend_napi_v8::accept_into_agent);
};
