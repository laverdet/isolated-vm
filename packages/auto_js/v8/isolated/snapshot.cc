module;
#include <cassert>
module v8_js;
import :isolated.snapshot;

namespace js::iv8::isolated {

// `SharedArrayBuffer` is not available in snapshot realms, I'm assuming because we can't be
// guaranteed the reviving realm will support SAB. This is workaround which installs SAB in a warmup
// context only by picking the constructor out from an instance. See also:
// `InitializeExperimentalGlobal` (in v8).
auto install_shared_array_buffer(context_lock_witness lock) -> void {
	auto context = lock.context();
	auto key = js::transfer_in_strict<v8::Local<v8::String>>(util::str<"SharedArrayBuffer">, lock);
	auto constructor_key = js::transfer_in_strict<v8::Local<v8::String>>(util::str<"constructor">, lock);
	auto instance = v8::SharedArrayBuffer::New(lock.isolate(), 0);
	auto constructor = unmaybe(instance->Get(context, constructor_key));
	unmaybe(context->Global()->DefineOwnProperty(context, key, constructor, v8::PropertyAttribute::DontEnum));
}

// `snapshot_blob`
struct snapshot_blob::preamble {
		std::uint64_t magic;
		std::uint64_t identity;
};

snapshot_blob::snapshot_blob(js::array_buffer bytes, const isolated::external_references& references) :
		bytes_{std::move(bytes)},
		external_references_{std::from_range, references.table()} {
	// Preamble: [ magic, identity, v8 blob ]
	auto view = std::span<const std::byte>{bytes_};
	auto header = preamble{};
	if (view.size() < sizeof(header)) {
		throw js::runtime_error{u"Invalid snapshot"};
	}
	std::memcpy(&header, view.data(), sizeof(header));
	if (header.magic != magic) {
		throw js::runtime_error{u"Invalid snapshot"};
	}
	if (header.identity != references.identity()) {
		throw js::runtime_error{u"Invalid snapshot"};
	}

	// `IsValid` aborts the process on a short blob
	constexpr auto minimum_size = 128UZ;
	auto blob = view.subspan(sizeof(header));
	data_ = v8::StartupData{.data = reinterpret_cast<const char*>(blob.data()), .raw_size = static_cast<int>(blob.size())};
	if (blob.size() < minimum_size || !data_.IsValid()) {
		throw js::runtime_error{u"Invalid snapshot"};
	}
}

snapshot_blob::snapshot_blob(v8::StartupData data, const isolated::external_references& references) :
		snapshot_blob{
			[ & ] -> js::array_buffer {
				// v8-allocated blob from `CreateBlob`, allocated with `new char[]`
				// NOLINTNEXTLINE(modernize-avoid-c-arrays)
				auto owner = std::unique_ptr<const char[]>{data.data};
				auto header = preamble{.magic = magic, .identity = references.identity()};
				auto blob = std::as_bytes(std::span{data.data, static_cast<std::size_t>(data.raw_size)});
				auto size = sizeof(header) + blob.size();
				// NOLINTNEXTLINE(modernize-avoid-c-arrays)
				auto block = std::make_shared_for_overwrite<std::byte[]>(size);
				auto bytes = std::span{block.get(), size};
				std::memcpy(bytes.data(), &header, sizeof(header));
				std::ranges::copy(blob, bytes.subspan(sizeof(header)).begin());
				return js::array_buffer{js::share_block, size, std::move(block)};
			}(),
			references
		} {}

// Data: [
//   entrypoint_count, capability_count,
//   entrypoints: [ name, module_record ]...,
//   capabilities: [ name, module_record, interface_shape ]...
// ]
auto snapshot_blob::add_modules(context_lock_witness lock, v8::SnapshotCreator& creator, const recorded_modules& modules) -> void {
	auto context = lock.context();
	auto add_count = [ & ](std::size_t count) -> void {
		creator.AddData(context, js::transfer_in_strict<v8::Local<v8::Primitive>>(static_cast<std::int32_t>(count), lock));
	};
	add_count(modules.entrypoints.size());
	add_count(modules.capabilities.size());
	for (auto [ name, module ] : modules.entrypoints) {
		creator.AddData(context, name);
		creator.AddData(context, module);
	}
	for (auto [ name, module, shape ] : modules.capabilities) {
		creator.AddData(context, name);
		creator.AddData(context, module);
		creator.AddData(context, shape);
	}
}

auto snapshot_blob::claim_modules(context_lock_witness lock) -> std::optional<recorded_modules> {
	auto context = lock.context();
	auto entrypoint_count_value = v8::Local<v8::Primitive>{};
	if (!context->GetDataFromSnapshotOnce<v8::Primitive>(0).ToLocal(&entrypoint_count_value)) {
		return std::nullopt;
	}
	auto count_of = [ & ](v8::Local<v8::Primitive> value) -> std::size_t {
		return static_cast<std::size_t>(js::transfer_out<std::int32_t>(value, lock));
	};
	auto entrypoint_count = count_of(entrypoint_count_value);
	auto capability_count = count_of(unmaybe(context->GetDataFromSnapshotOnce<v8::Primitive>(1)));
	constexpr auto header_size = 2UZ;
	auto capabilities_offset = header_size + (entrypoint_count * 2);
	auto entrypoints = std::vector{
		std::from_range,
		std::views::iota(0UZ, entrypoint_count) |
			std::views::transform([ & ](std::size_t index) -> recorded_modules::entrypoint {
				auto offset = header_size + (index * 2);
				return {
					.name = unmaybe(context->GetDataFromSnapshotOnce<v8::String>(offset)),
					.module = unmaybe(context->GetDataFromSnapshotOnce<v8::Module>(offset + 1)).As<module_record>(),
				};
			}),
	};
	auto capabilities = std::vector{
		std::from_range,
		std::views::iota(0UZ, capability_count) |
			std::views::transform([ & ](std::size_t index) -> recorded_modules::capability {
				auto offset = capabilities_offset + (index * 3);
				return {
					.name = unmaybe(context->GetDataFromSnapshotOnce<v8::String>(offset)),
					.module = unmaybe(context->GetDataFromSnapshotOnce<v8::Module>(offset + 1)).As<module_record>(),
					.shape = unmaybe(context->GetDataFromSnapshotOnce<v8::Value>(offset + 2)),
				};
			}),
	};
	return recorded_modules{
		.entrypoints = std::move(entrypoints),
		.capabilities = std::move(capabilities),
	};
}

// `snapshot_remote_handle_lock`
snapshot_remote_handle_lock::snapshot_remote_handle_lock(isolate_lock_witness lock, snapshot_agent& agent) :
		remote_handle_lock{agent.make_remote_handle_lock(lock)} {}

// `snapshot_agent`
snapshot_agent::snapshot_agent(isolated::external_references references, std::optional<snapshot_blob> cold) :
		isolated_platform_agent{util::type_tag::of<snapshot_agent>()},
		isolate_group_{v8::IsolateGroup::Create()},
		queue_{std::make_shared<snapshot_agent_storage>()},
		allocator_{v8::ArrayBuffer::Allocator::NewDefaultAllocator()},
		external_references_{std::move(references)},
		cold_{std::move(cold)},
		isolate_{v8::Isolate::Allocate(isolate_group_)} {
	set_platform_isolate(isolate_.get());
	auto params = v8::Isolate::CreateParams{};
	params.array_buffer_allocator_shared = allocator_;
	params.external_references = external_references_.table().data();
	if (cold_) {
		params.snapshot_blob = &cold_->startup_data();
	}
	// nb: Enters the isolate
	creator_.emplace(isolate_.get(), params);
	auto lock = witness();
	auto handle_scope = v8::HandleScope{lock.isolate()};
	auto context = v8::Context::New(lock.isolate());
	if (cold_) {
		context_scope_operation(lock, context, install_shared_array_buffer);
	}
	context_.Reset(lock.isolate(), context);
}

snapshot_agent::~snapshot_agent() {
	// Reset everything which might be held by an abandoned handle
	remote_handle_list_.clear(witness());
	reset_class_templates();
	context_.Reset();
	// Exits the isolate
	creator_.reset();
	// Dropped tasks may own handles, which were reset above
	std::ignore = queue_->take();
	isolate_.reset();
}

auto snapshot_agent::clock_time() -> std::int64_t {
	auto now = std::chrono::system_clock::now().time_since_epoch();
	return static_cast<std::int64_t>(duration_cast<std::chrono::milliseconds>(now).count());
}

auto snapshot_agent::make_remote_handle_lock(isolate_lock_witness lock) -> remote_handle_lock {
	auto reset_handle = util::alias_weak_ptr(std::weak_ptr{queue_}, &queue_->reset_handle());
	return remote_handle_lock{lock, remote_handle_list_, std::move(reset_handle)};
}

auto snapshot_agent::task_runner(v8::TaskPriority /*priority*/) -> std::shared_ptr<v8::TaskRunner> {
	return queue_;
}

auto snapshot_agent::run() -> std::move_only_function<auto()->void> {
	auto lock = witness();
	while (auto task = queue_->wait()) {
		auto handle_scope = v8::HandleScope{lock.isolate()};
		task(snapshot_isolate_lock{lock, *this});
	}
	if (auto request = queue_->take_finish()) {
		auto result = finish(std::move(request->params));
		return [ completion = std::move(request->completion), result = std::move(result) ] mutable -> void {
			completion(std::move(result));
		};
	} else {
		// Abandoned
		return queue_->take_closed();
	}
}

auto snapshot_agent::scratch_context() -> v8::Local<v8::Context> {
	return context_.Get(witness().isolate());
}

auto snapshot_agent::revive(isolate_lock_witness lock) -> snapshot_agent& {
	auto* agent = isolated_platform_agent::revive(lock).as<snapshot_agent>();
	assert(agent != nullptr);
	return *agent;
}

auto snapshot_agent::finish(snapshot_agent::finish_params params) -> std::expected<snapshot_blob, js::error_value> {
	using expected_type = std::expected<void, js::error_value>;
	using serialize_api_callback = auto(v8::Local<v8::Object>, void*, util::c_function_data)->v8::StartupData;
	auto lock = witness();

	// API wrapper callback which fails if any host objects are in the heap
	auto found_host_object = false;
	auto serialize_api_wrapper = [ & ](v8::Local<v8::Object> /*holder*/, void* cpp_heap_pointer) -> v8::StartupData {
		if (cpp_heap_pointer != nullptr) {
			found_host_object = true;
		}
		return {};
	};
	auto serialize_c_fn = util::c_function_ref<serialize_api_callback>{serialize_api_wrapper};
	auto api_wrapper_serializer = v8::SerializeAPIWrapperCallback{serialize_c_fn.function(), serialize_c_fn.data()};

	auto result = [ & ] -> expected_type {
		auto agent_lock = snapshot_isolate_lock{lock, *this};
		auto handle_scope = v8::HandleScope{lock.isolate()};
		auto context = scratch_context();
		auto result = context_scope_operation(agent_lock, context, [ & ](const snapshot_context_lock& lock) -> expected_type {
			auto deref = [ & ](const shared_remote<module_record>& module) -> v8::Local<module_record> { return module->deref(lock); };
			auto link_record = module_link_record{
				.modules = std::vector<v8::Local<v8::Module>>{std::from_range, params.modules | std::views::transform(deref)},
				.payload = std::move(params.payload),
			};
			auto roots = std::vector{std::from_range, params.entrypoints | std::views::values | std::views::transform(deref)};
			auto result = invoke_externalized_error_scope(lock, [ & ] -> expected_type {
				for (auto module : roots) {
					module->link(lock, link_record);
				}
				for (auto module : roots) {
					auto completion = module->evaluate(lock);
					if (!completion) {
						throw js::type_error{u"Snapshot module is async"};
					} else if (!*completion) {
						return expected_type{std::unexpect, std::move(*completion).error()};
					}
				}
				if (!cold_) {
					auto transfer_name = [ & ](const std::u16string& name) -> v8::Local<v8::String> {
						return js::transfer_in_strict<v8::Local<v8::String>>(name, lock);
					};
					auto modules = snapshot_blob::recorded_modules{
						.entrypoints = std::vector{
							std::from_range,
							std::views::zip(params.entrypoints | std::views::keys, roots) |
								std::views::transform([ & ](const auto& entry) -> snapshot_blob::recorded_modules::entrypoint {
									auto [ specifier, module ] = entry;
									return {
										.name = transfer_name(specifier),
										.module = module,
									};
								}),
						},
						.capabilities = std::vector{
							std::from_range,
							params.capabilities | std::views::transform([ & ](const snapshot_agent::finish_params::capability& capability) -> snapshot_blob::recorded_modules::capability {
								return {
									.name = transfer_name(capability.name),
									.module = deref(capability.module),
									.shape = capability.shape->deref(lock),
								};
							}),
						},
					};
					snapshot_blob::add_modules(lock, *creator_, modules);
				}
				return {};
			});
			return std::move(result).value().and_then([](expected_type result) -> expected_type { return result; });
		});
		// Clear globals before snapshotting
		remote_handle_list_.clear(lock);
		reset_class_templates();
		context_.Reset();
		if (result) {
			if (cold_) {
				lock.isolate()->ContextDisposedNotification(v8::ContextDependants::kNoDependants);
				context = v8::Context::New(lock.isolate());
				auto context_lock = context_lock_witness::make_witness(lock, context);
				snapshot_blob::add_modules(context_lock, *creator_, snapshot_blob::claim_modules(context_lock).value_or(snapshot_blob::recorded_modules{}));
			}
			creator_->SetDefaultContext(context, {}, {}, api_wrapper_serializer);
		}
		return result;
	}();
	if (!result) {
		return std::unexpected{std::move(result).error()};
	}
	auto blob = snapshot_blob{creator_->CreateBlob(v8::SnapshotCreator::FunctionCodeHandling::kKeep), external_references_};
	if (found_host_object) {
		return std::unexpected<js::error_value>{js::type_error{u"Snapshot contains a host object"}};
	}
	return blob;
}

// `snapshot_agent_storage`
auto snapshot_agent_storage::close(closed_type closed) -> void {
	auto lock = storage_.write_notify();
	lock->closed = true;
	lock->on_closed = std::move(closed);
}

auto snapshot_agent_storage::expire(expired_remote_type remote) noexcept -> void {
	push([ remote = std::move(remote) ](const snapshot_isolate_lock& lock) mutable -> void {
		remote->reset(lock);
		lock->remote_handle_list().erase(*remote);
	});
}

auto snapshot_agent_storage::finish(snapshot_agent::finish_params params, completion_type completion) -> void {
	auto lock = storage_.write_notify();
	lock->closed = true;
	lock->finish.emplace(std::move(params), std::move(completion));
}

auto snapshot_agent_storage::post(platform::task_type task) -> void {
	push([ task = std::move(task) ](const snapshot_isolate_lock& /*lock*/) mutable -> void { task->Run(); });
}

auto snapshot_agent_storage::post_delayed(platform::task_type /*task*/, std::chrono::steady_clock::duration /*timeout*/) -> void {}

auto snapshot_agent_storage::push(task_type task) -> void {
	auto lock = storage_.write_notify();
	lock->tasks.push_back(std::move(task));
}

auto snapshot_agent_storage::take() -> std::deque<task_type> {
	auto lock = storage_.write_notify();
	lock->closed = true;
	return std::exchange(lock->tasks, {});
}

auto snapshot_agent_storage::take_closed() -> closed_type {
	return std::exchange(storage_.write()->on_closed, {});
}

auto snapshot_agent_storage::take_finish() -> std::optional<finish_request> {
	return std::exchange(storage_.write()->finish, std::nullopt);
}

auto snapshot_agent_storage::wait() -> task_type {
	auto lock = storage_.write_waitable([](const storage& storage) -> bool {
		return storage.closed || !storage.tasks.empty();
	});
	lock.wait();
	if (lock->tasks.empty()) {
		return {};
	}
	auto task = std::move(lock->tasks.front());
	lock->tasks.pop_front();
	return task;
}

} // namespace js::iv8::isolated
