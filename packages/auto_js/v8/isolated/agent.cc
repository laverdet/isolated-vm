module;
#include <cassert>
module v8_js;
import :isolated.agent;
import :isolated.cluster;
import std;

namespace js::iv8::isolated {

// `agent_remote_handle_lock`
agent_remote_handle_lock::agent_remote_handle_lock(isolate_lock_witness lock, agent_host& agent) :
		remote_handle_lock{agent.make_remote_handle_lock(lock)} {}

// `agent_collected_handle_lock`
agent_collected_handle_lock::agent_collected_handle_lock(isolate_lock_witness lock, agent_host& agent) :
		collected_handle_lock{agent.make_collected_handle_lock(lock)} {}

// `agent_storage`
agent_storage::agent_storage(isolated::cluster& cluster, const util::thread::name_hint& thread_name) :
		cluster_{cluster},
		isolate_group_{v8::IsolateGroup::Create()},
		cpu_time_{std::make_shared<agent_cpu_time>()},
		foreground_runner_{cluster.foreground_thread_cache(), cpu_time_->foreground, thread_name} {}

// NOLINTNEXTLINE(performance-unnecessary-value-param)
auto agent_storage::release(std::shared_ptr<agent_storage> storage) -> void {
	storage->cluster_.get().release_agent_storage(std::move(storage));
}

// `agent_handle`
agent_handle::agent_handle(agent_host& host, std::weak_ptr<agent_host> weak_host) :
		host_{std::move(weak_host)} {
	if (host.handle_count_.fetch_add(1, std::memory_order_relaxed) == 0) {
		// A terminated host will not be retained
		if (!host.executor_.is_terminated()) {
			host.self_handle_.store(host_.lock(), std::memory_order_relaxed);
		}
	}
}

agent_handle::agent_handle(const agent_handle& handle) :
		host_{handle.host_},
		weak_{handle.weak_} {
	if (!weak_) {
		if (auto host = host_.lock()) {
			host->handle_count_.fetch_add(1, std::memory_order_relaxed);
		}
	}
}

agent_handle::~agent_handle() {
	if (!weak_) {
		if (auto host = host_.lock()) {
			if (
				host->handle_count_.load(std::memory_order_acquire) == 1 ||
				host->handle_count_.fetch_sub(1, std::memory_order_acq_rel) == 1
			) {
				host->self_handle_.store(nullptr, std::memory_order_relaxed);
			}
		}
	}
}

auto agent_handle::operator==(const agent_host& host) const -> bool {
	return util::same_control_block(host_, host.weak_from_this());
}

auto agent_handle::operator==(const agent_handle& handle) const -> bool {
	return util::same_control_block(host_, handle.host_);
}

agent_handle::operator bool() const {
	return !util::same_control_block(host_, std::weak_ptr<agent_host>{});
}

auto agent_handle::dispose(dispose_callback_type after_callback) -> void {
	if (auto host = host_.lock()) {
		assert(!host->dispose_callback_);
		host->dispose_callback_ = std::move(after_callback);
		if (!host->sever()) {
			auto dispose_callback = std::exchange(host->dispose_callback_, {});
			dispose_callback();
		}
	} else {
		after_callback();
	}
}

auto agent_handle::lock_host() const -> std::shared_ptr<agent_host> {
	auto host = host_.lock();
	if (host && host->executor_.is_terminated()) {
		host.reset();
	}
	return host;
}

// `agent_host`
agent_host::agent_host(
	std::shared_ptr<agent_storage> storage,
	behavior_params&& params
) :
		isolated_platform_agent{util::type_tag::of<agent_host>()},
		storage_{std::move(storage)},
		snapshot_{std::move(params).snapshot},
		memory_policy_{std::move(params).memory_policy},
		clock_{params.clock},
		reset_handle_callback_{reset_handle_type{std::cw<&agent_host::remote_expiration_callback>, *this}},
		random_seed_{params.random_seed},
		on_fatal_error_{std::move(params).on_fatal_error} {
	executor_.initialize(storage_->isolate_group(), [ & ](v8::Isolate* isolate) noexcept -> auto {
		set_platform_isolate(isolate);
		v8::Isolate::CreateParams params;
		auto memory_params = memory_policy_->make_create_params();
		params.constraints = memory_params.constraints;
		params.array_buffer_allocator_shared = memory_params.allocator;
		transfer_allocator_ = std::move(memory_params.allocator);
		if (snapshot_) {
			params.snapshot_blob = &snapshot_->startup_data();
			params.external_references = snapshot_->external_references();
		}
		return params;
	});
	auto* isolate = executor_.isolate();
	auto& scheduler = storage_->foreground_runner().scheduler();
	scheduler.initialize(isolate, executor_.stop_token());
	isolate->SetCaptureStackTraceForUncaughtExceptions(true);
	isolate->SetMicrotasksPolicy(v8::MicrotasksPolicy::kExplicit);
	isolate->SetFatalErrorHandler(recovery_frame::fatal_callback);
	memory_policy_->initialize(executor_);
}

agent_host::~agent_host() {
	// Deallocate isolate (before `agent_storage`)
	memory_policy_->disposed();
	executor_.reset();
	// Release storage
	agent_storage::release(std::move(storage_));
	// Notify client
	if (dispose_callback_) {
		dispose_callback_();
	}
}

auto agent_host::destroy_handles(std::function_ref<auto(isolate_lock_witness) noexcept -> void> destroy) -> void {
	// Terminate foreground runner
	auto& scheduler = storage_->foreground_runner().scheduler();
	scheduler.terminate();
	scheduler.join();
	scheduler.reset();
	// Destroy handles
	auto lock = isolate_destructor_lock{executor_.isolate()};
	scratch_context_.Reset();
	remote_handle_list_.clear(lock);
	autorelease_pool_.clear();
	destroy(lock);
}

auto agent_host::make_context() -> v8::Local<v8::Context> {
	if (scratch_context_issued_) {
		scratch_context_.Reset();
	}
	scratch_context_issued_ = true;
	return scratch_context();
}

auto agent_host::make_collected_handle_lock(isolate_lock_witness lock) -> collected_handle_lock {
	return collected_handle_lock{lock, autorelease_pool_};
}

auto agent_host::make_remote_handle_lock(isolate_lock_witness lock) -> remote_handle_lock {
	auto reset_handle = util::alias_weak_ptr(weak_from_this(), &reset_handle_callback_);
	return remote_handle_lock{lock, remote_handle_list_, std::move(reset_handle)};
}

auto agent_host::remote_expiration_callback(expired_remote_type remote) noexcept -> void {
	storage_->foreground_runner().schedule_handle_task(
		[ this, remote = std::move(remote) ](util::inplace_stop_token /*stop_token*/) -> void {
			auto lock = isolate_lock_witness::make_witness(executor_.isolate());
			remote->reset(lock);
			remote_handle_list_.erase(*remote);
		}
	);
}

auto agent_host::scratch_context() -> v8::Local<v8::Context> {
	if (scratch_context_.IsEmpty()) {
		auto context = with_random_seed(random_seed_, [ & ] -> auto {
			return v8::Context::New(executor_.isolate());
		});
		scratch_context_.Reset(executor_.isolate(), context);
		constexpr auto callback = [](const v8::WeakCallbackInfo<agent_host>& info) -> void {
			auto& agent = *info.GetParameter();
			agent.scratch_context_.Reset();
			agent.scratch_context_issued_ = false;
		};
		scratch_context_.SetWeak(this, callback, v8::WeakCallbackType::kParameter);
		return context;
	} else {
		return scratch_context_.Get(executor_.isolate());
	}
}

auto agent_host::sever() -> bool {
	auto terminated = executor_.terminate();
	self_handle_.store(nullptr, std::memory_order_release);
	return terminated;
}

auto agent_host::background_cpu_time() -> std::shared_ptr<util::cpu_time_accumulator> {
	return std::shared_ptr<util::cpu_time_accumulator>{storage_->cpu_time(), &storage_->cpu_time()->background};
}

auto agent_host::begin_tick() -> void {
	std::visit([](auto& clock) -> void { clock.begin_tick(); }, clock_);
}

auto agent_host::clock_time() -> std::int64_t {
	return std::visit(
		[](auto& clock) -> std::int64_t {
			auto unix_time = std::chrono::system_clock::time_point{clock.clock_time()};
			auto ms_time = duration_cast<std::chrono::milliseconds>(unix_time.time_since_epoch());
			return static_cast<std::int64_t>(ms_time.count());
		},
		clock_
	);
}

auto agent_host::task_runner(v8::TaskPriority priority) -> std::shared_ptr<v8::TaskRunner> {
	auto runner = std::shared_ptr<platform::foreground_runner>{storage_, &storage_->foreground_runner()};
	return platform::foreground_runner::get_for_priority(std::move(runner), priority);
}

auto agent_host::abandon_for_fatal(const std::shared_ptr<agent_host>& host, const fatal_error& error) noexcept -> void {
	// No more tasks will run
	auto& scheduler = host->storage_->foreground_runner().scheduler();
	scheduler.reset();
	scheduler.terminate();
	// Retain the `shared_ptr` forever
	std::ignore = util::release_shared_ptr_control_block(host);
	host->storage_->cluster().retain_for_fatal(*host->storage_);
	// Release the isolate before notifying the client, since the client may respond with `dispose()`
	auto was_terminated = host->executor_.abandon_for_fatal();
	// Clear out shared references
	host->autorelease_pool_.clear();
	if (host->on_fatal_error_) {
		host->on_fatal_error_(error);
	}
	// If `dispose()` was already requested then the destructor which would have delivered its
	// callback will never run
	if (was_terminated) {
		if (auto dispose_callback = std::exchange(host->dispose_callback_, {})) {
			dispose_callback();
		}
	}
}

auto agent_host::get_current(v8::Isolate* isolate) -> agent_host& {
	auto* host = try_current(isolate);
	assert(host != nullptr);
	return *host;
}

auto agent_host::try_current(v8::Isolate* isolate) -> agent_host* {
	return get_platform_isolate(isolate).as<agent_host>();
}

auto agent_host::revive(isolate_lock_witness lock) -> agent_host& {
	auto* host = try_current(lock.isolate());
	if (host == nullptr) {
		throw js::runtime_error{u"Not available during snapshot creation"};
	}
	return *host;
}

} // namespace js::iv8::isolated
