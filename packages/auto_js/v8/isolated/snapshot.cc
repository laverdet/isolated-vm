module;
#include <cassert>
module v8_js;
import :isolated.snapshot;

namespace js::iv8::isolated {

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

// `snapshot_remote_handle_lock`
snapshot_remote_handle_lock::snapshot_remote_handle_lock(isolate_lock_witness lock, snapshot_agent& agent) :
		remote_handle_lock{agent.make_remote_handle_lock(lock)} {}

// `snapshot_agent`
snapshot_agent::snapshot_agent(isolated::external_references references) :
		isolated_platform_agent{util::type_tag::of<snapshot_agent>()},
		isolate_group_{v8::IsolateGroup::Create()},
		queue_{std::make_shared<snapshot_agent_storage>()},
		allocator_{v8::ArrayBuffer::Allocator::NewDefaultAllocator()},
		external_references_{std::move(references)},
		isolate_{v8::Isolate::Allocate(isolate_group_)} {
	set_platform_isolate(isolate_.get());
	auto params = v8::Isolate::CreateParams{};
	params.array_buffer_allocator_shared = allocator_;
	params.external_references = external_references_.table().data();
	// nb: Enters the isolate
	creator_.emplace(isolate_.get(), params);
	auto lock = witness();
	auto handle_scope = v8::HandleScope{lock.isolate()};
	context_.Reset(lock.isolate(), v8::Context::New(lock.isolate()));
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

auto snapshot_agent::run() -> util::move_only_function<auto()->void> {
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

auto snapshot_agent::finish(snapshot_params params) -> std::expected<snapshot_blob, js::error_value> {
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
			auto roots = std::vector{std::from_range, params.entrypoints | std::views::keys | std::views::transform(deref)};
			auto result = invoke_externalized_error_scope(lock, [ & ] -> expected_type {
				for (auto module : roots) {
					module->link(lock, link_record);
					if (module->IsGraphAsync()) {
						return expected_type{std::unexpect, js::type_error{u"Snapshot module is async"}};
					}
				}
				for (auto module : roots) {
					auto result = module->evaluate(lock);
					if (!result) {
						return expected_type{std::unexpect, std::move(result).error()};
					}
				}
				// Data: [ count, [ module, specifier ]... ]
				creator_->AddData(lock.context(), js::transfer_in_strict<v8::Local<v8::Number>>(static_cast<std::uint32_t>(roots.size()), lock));
				for (auto [ module, specifier ] : std::views::zip(roots, params.entrypoints | std::views::values)) {
					creator_->AddData(lock.context(), module);
					creator_->AddData(lock.context(), js::transfer_in_strict<v8::Local<v8::String>>(specifier, lock));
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

auto snapshot_agent_storage::finish(snapshot_params params, completion_type completion) -> void {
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
