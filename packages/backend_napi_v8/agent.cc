module backend_napi_v8;
import :agent;
import :native_module;
import :realm;
import :runtime;
import :utility;
import std;
import util;

namespace backend_napi_v8 {

// `agent_handle_value`
auto agent_handle_value::create(const environment::lock& lock, std::optional<create_options> options_optional) -> forward_promise_type {
	using namespace js::iv8::isolated;
	auto options = std::move(options_optional).value_or(create_options{});
	auto& cluster = lock->cluster();
	auto [ promise, resolver ] = make_promise(
		lock,
		[](
			const environment::lock& lock,
			agent_handle agent,
			shared_cpu_time_type cpu_time
		) -> auto {
			return js::forward{class_template(lock)->construct(lock, std::move(agent), std::move(cpu_time))};
		}
	);
	auto memory_policy_ = [ & ] -> memory_policy::covariant {
		auto limit = options.memory_limit_bytes.value_or(0);
		if (limit == 0) {
			return {};
		} else {
			auto casted = static_cast<std::size_t>(limit);
			if (static_cast<double>(casted) != limit) {
				throw js::range_error("Invalid memoryLimitBytes: {}\n", limit);
			}
			return {std::in_place_type<memory_policy::limited>, limit};
		}
	};
	auto clock_ = [ & ] -> clock::any_clock {
		auto clock_option = options.clock.value_or(clock_system{});
		return std::visit(
			util::overloaded{
				[](const clock_deterministic& options) -> clock::any_clock {
					return clock::deterministic{options.epoch, js::js_clock::duration{options.interval}};
				},
				[](const clock_microtask& options) -> clock::any_clock {
					return clock::microtask{options.epoch};
				},
				[](const clock_realtime& options) -> clock::any_clock {
					return clock::realtime{options.epoch};
				},
				[](const clock_system& /*options*/) -> clock::any_clock {
					return clock::system{};
				},
			},
			clock_option
		);
	};

	// `onCatastrophicError`
	auto on_fatal_error_ = [ & ] -> behavior_params::fatal_error_callback_type {
		if (!options.on_catastrophic_error) {
			return {};
		}
		auto on_error =
			// NOLINTNEXTLINE(bugprone-exception-escape)
			[ scheduler = lock->scheduler(),
				callback = js::napi::make_shared_remote(lock, **options.on_catastrophic_error) ](
				const js::iv8::fatal_error& error
			) noexcept -> void {
			scheduler(
				[](
					napi_env nenv,
					napi_value /*nothing*/,
					const js::napi::shared_remote<js::function_tag>& callback,
					std::string message
				) -> void {
					auto& env = napi::environment::unsafe_get_environment_as<environment>(nenv);
					auto lock = environment::lock{napi::environment_lock_witness::make_witness(env), env};
					napi::invoke_uncaught_error_scope(lock, [ & ] -> void {
						callback->deref(lock)->call(lock, std::move(message));
					});
				},
				callback,
				std::format("{} {}", error.location(), error.message())
			);
		};
		return on_error;
	};

	// `snapshot`
	auto snapshot_ = [ & ] -> std::optional<snapshot_blob> {
		return options.snapshot.transform([ & ](const snapshot_options& snapshot) -> auto {
			return snapshot.acquire_blob(lock, snapshot.external_references());
		});
	};

	cluster.make_agent(
		std::in_place_type<agent_environment>,
		{
			.memory_policy = memory_policy_(),
			.clock = clock_(),
			.random_seed = options.random_seed,
			.on_fatal_error = on_fatal_error_(),
			.snapshot = snapshot_(),
		},
		[ dispatch = std::move(resolver) ](
			const agent_handle::lock& lock,
			agent_handle agent
		) mutable -> void {
			lock->environment().initialize(lock);
			dispatch(std::move(agent), lock->cpu_time());
		}
	);

	return js::forward{promise};
}

auto agent_handle_value::background_time() const -> double {
	return duration_cast<js::js_clock::duration>(cpu_time_->background.elapsed()).count();
}

auto agent_handle_value::foreground_time() const -> double {
	return duration_cast<js::js_clock::duration>(cpu_time_->foreground.elapsed()).count();
}

auto agent_handle_value::create_realm(const environment::lock& lock, create_realm_options options) -> forward_promise_type {
	return realm_handle::create(lock, agent_, std::move(options));
}

auto agent_handle_value::compile_module(const environment::lock& lock, js::string_t source_text, compile_module_options options) -> forward_promise_type {
	return host_module_handle::compile(lock, agent_, agent_, std::move(source_text), std::move(options));
}

auto agent_handle_value::compile_script(const environment::lock& lock, js::string_t source_text, compile_script_options options) -> forward_promise_type {
	return host_script_handle::compile_script(lock, agent_, std::move(source_text), std::move(options));
}

auto agent_handle_value::get_heap_statistics(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(lock);
	agent_.schedule(
		[](const agent_handle::lock& lock, auto resolver) -> void {
			auto heap = v8::HeapStatistics{};
			lock.isolate()->GetHeapStatistics(&heap);
			resolver.resolve(heap);
		},
		std::move(resolver)
	);
	return js::forward{promise};
}

auto agent_handle_value::instantiate_runtime(const environment::lock& lock) -> forward_promise_type {
	auto [ promise, resolver ] = make_promise(
		lock,
		[](const environment::lock& lock, host_module_handle module) -> auto {
			return js::forward{host_module_handle::class_template(lock)->construct(lock, std::move(module))};
		}
	);
	agent_.schedule(
		[](const agent_handle::lock& lock, auto resolver) -> void {
			resolver(host_module_handle{agent_handle{*lock}, make_shared_remote(lock, lock->environment().instantiate_runtime(lock))});
		},
		std::move(resolver)
	);
	return js::forward{promise};
}

auto agent_handle_value::dispose_async(const environment::lock& lock) -> forward_promise_type {
	if (disposed_) {
		return js::forward{disposed_.get(lock)};
	}
	auto [ promise, resolver ] = make_promise(lock);
	disposed_.reset(lock, promise);
	agent_.dispose([ resolver = std::move(resolver) ] mutable noexcept -> auto {
		resolver.resolve(js::undefined{});
	});
	return js::forward{promise};
}

auto agent_handle_value::steady_clock_time() -> double {
	return duration_cast<js::js_clock::duration>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

auto agent_handle_value::class_template(const environment::lock& lock) -> js::napi::local_of<class_tag_of<agent_handle_value>> {
	return lock->class_template(
		std::type_identity<agent_handle_value>{},
		lock,
		js::class_template{
			js::class_constructor{util::str<"Agent">},
			js::class_getter{util::str<"backgroundTime">, std::cw<&agent_handle_value::background_time>},
			js::class_getter{util::str<"foregroundTime">, std::cw<&agent_handle_value::foreground_time>},
			js::class_method{util::str<"compileModule">, std::cw<&agent_handle_value::compile_module>},
			js::class_method{util::str<"compileScript">, std::cw<&agent_handle_value::compile_script>},
			js::class_method{util::str<"createRealm">, std::cw<&agent_handle_value::create_realm>},
			js::class_method{util::str<"disposeAsync">, std::cw<&agent_handle_value::dispose_async>},
			js::class_method{util::str<"getHeapStatistics">, std::cw<&agent_handle_value::get_heap_statistics>},
			js::class_method{util::str<"instantiateRuntime">, std::cw<&agent_handle_value::instantiate_runtime>},
			js::class_static{util::str<"create">, &create},
		}
	);
}

// `snapshot_options`
auto snapshot_options::acquire_blob(
	const environment::lock& lock,
	const js::iv8::isolated::external_references& references
) const -> js::iv8::isolated::snapshot_blob {
	// Shares the data block with the caller's `Uint8Array`
	auto view = js::transfer_out<js::napi::value_of<js::typed_array_tag_of<std::uint8_t>>>(*payload, lock);
	auto block = js::data_block{view.buffer()};
	auto bytes = std::as_bytes(std::span<std::uint8_t>{view});
	// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
	auto* data = block.data() + view.byte_offset();
	auto slice = js::data_block{bytes.size(), {std::move(block).acquire_ownership(), data}};
	return js::iv8::isolated::snapshot_blob{
		js::array_buffer{js::share_block, std::move(slice)},
		references,
	};
}

auto snapshot_options::external_references() const -> js::iv8::isolated::external_references {
	return snapshot_external_references(native_modules.value_or(native_modules_type{}));
}

auto snapshot_external_references(std::span<const native_module_handle::transfer_type> native_modules) -> js::iv8::isolated::external_references {
	constexpr auto address_of = [](auto* callback) -> std::intptr_t {
		return reinterpret_cast<std::intptr_t>(callback);
	};
	constexpr auto count_references = [](const auto& module) {
		return module->interface().registration.references.size();
	};
	// Initialize address vector (target of trampoline)
	auto addresses_counts = native_modules | std::views::transform(count_references);
	auto addresses = std::vector<std::intptr_t>{};
	addresses.reserve(std::ranges::fold_left(addresses_counts, std::size_t{1}, std::plus{}));
	addresses.push_back(address_of(&isolated_vm::addon_function_trampoline));
	// Initialize identity vector (sanity checking)
	auto identity = std::vector<std::uint64_t>{};
	identity.reserve(native_modules.size());
	// Fill vectors
	for (const auto& module : native_modules) {
		const auto& registration = module->interface().registration;
		identity.push_back(registration.identity);
		addresses.append_range(registration.references | std::views::transform(address_of));
	}
	return {runtime_interface::snapshot_external_references(), util::hash_identity(identity), addresses};
}

} // namespace backend_napi_v8
