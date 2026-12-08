#include "execution.h"
#include "environment.h"
#include "functor_runners.h"
#include "run_with_timeout.h"
#include "external_copy/error.h"
#include "lib/timer.h"
#include <algorithm>
#include <utility>

namespace ivm {
namespace {

class DeadlineTask final : public Runnable {
	public:
		explicit DeadlineTask(std::weak_ptr<Execution> execution) : execution{std::move(execution)} {}
		void Run() final {
			if (auto current = execution.lock()) {
				current->FailTimeout();
			}
		}
	private:
		std::weak_ptr<Execution> execution;
};

class DeadlineWake final : public Runnable {
	public:
		DeadlineWake(std::weak_ptr<IsolateEnvironment> env, std::weak_ptr<Execution> execution) :
			env{std::move(env)}, execution{std::move(execution)} {}
		void Run() final {
			if (auto current = env.lock(); current && !current->terminated) {
				auto lock = current->GetScheduler().Lock();
				lock->tasks.push(std::make_unique<DeadlineTask>(execution));
				lock->WakeIsolate(std::move(current));
			} else if (auto current_execution = execution.lock()) {
				current_execution->ReleaseKeepalive();
			}
		}
	private:
		std::weak_ptr<IsolateEnvironment> env;
		std::weak_ptr<Execution> execution;
};

} // namespace

Execution::Execution(IsolateEnvironment& env, uint32_t timeout_ms) :
	env{env.weak_from_this()},
	default_holder{Executor::GetDefaultEnvironment().GetHolder()},
	default_runner{PlatformDelegate::GetForegroundTaskRunner(Executor::GetDefaultEnvironment().GetIsolate())},
	deadline{timeout_ms == 0 ? std::chrono::steady_clock::time_point::max() : std::chrono::steady_clock::now() + std::chrono::milliseconds{timeout_ms}} {}

auto Execution::New(IsolateEnvironment& env, uint32_t timeout_ms) -> std::shared_ptr<Execution> {
	return env.IsDefault() ? nullptr : std::shared_ptr<Execution>{new Execution{env, timeout_ms}};
}

void Execution::Retain() {
	if (error || deadline == std::chrono::steady_clock::time_point::max() || retained.load(std::memory_order_relaxed)) {
		return;
	}
	auto current_env = env.lock();
	if (!current_env || current_env->terminated) {
		return;
	}
	auto holder = default_holder.lock();
	if (!holder) {
		return;
	}
	retained.store(true, std::memory_order_release);
	LockedScheduler::IncrementUvRefForIsolate(holder);
	current_env->RegisterRetainedExecution(weak_from_this());
	timer = std::make_unique<timer_t>(Remaining(), [weak_env = env,
		weak_execution = weak_from_this(), runner = default_runner](void* next) {
		if (auto current = runner.lock()) {
			current->PostTask(std::make_unique<DeadlineWake>(weak_env, weak_execution), v8::SourceLocation{});
		}
		timer_t::chain(next);
	});
}

Execution::~Execution() {
	Release();
}

void Execution::ReleaseKeepalive() {
	if (retained.exchange(false, std::memory_order_acq_rel)) {
		LockedScheduler::DecrementUvRefForIsolate(default_holder.lock());
	}
}

void Execution::Release() {
	timer.reset();
	ReleaseKeepalive();
}

void Execution::Run(const std::function<void()>& fn, bool finish_native_task) {
	auto& current = IsolateEnvironment::GetCurrent();
	ExecutionScope scope{current, shared_from_this()};
	if (HasFailed()) {
		FailTimeout();
		if (finish_native_task && !current.terminated) {
			// V8 must finish the native job, but its expired JavaScript must not resume.
			v8::TryCatch try_catch{current.GetIsolate()};
			++current.terminate_depth;
			current.GetIsolate()->TerminateExecution();
			try {
				fn();
				current.GetIsolate()->PerformMicrotaskCheckpoint();
			} catch (const RuntimeError&) {}
			if (--current.terminate_depth == 0 && !current.terminated) {
				current.GetIsolate()->CancelTerminateExecution();
			}
		}
		return;
	}
	FunctorRunners::RunCatchExternal(current.DefaultContext(), [&]() {
		RunWithTimeout(Remaining(), [&]() {
			fn();
			return v8::Undefined(current.GetIsolate()).As<v8::Value>();
		});
	}, [&](std::unique_ptr<ExternalCopy> failure) {
		Fail(std::move(failure));
	});
}

auto Execution::Remaining() const -> uint32_t {
	if (deadline == std::chrono::steady_clock::time_point::max()) {
		return 0;
	}
	auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
	return static_cast<uint32_t>(std::max<int64_t>(remaining, 1));
}

auto Execution::HasFailed() const -> bool {
	return error || std::chrono::steady_clock::now() >= deadline;
}

void Execution::Fail(std::shared_ptr<ExternalCopy> failure) {
	if (error) {
		return;
	}
	error = std::move(failure);
	auto pending = std::exchange(watchers, {});
	for (const auto& [owner, callback] : pending) {
		callback(error);
	}
	Release();
}

void Execution::FailTimeout() {
	Fail(std::make_shared<ExternalCopyError>(ExternalCopyError::ErrorType::Error, "Script execution timed out."));
}

void Execution::Watch(const void* owner, std::function<void(std::shared_ptr<ExternalCopy>)> callback) {
	if (error) {
		callback(error);
	} else {
		watchers.insert_or_assign(owner, std::move(callback));
	}
}

void Execution::Unwatch(const void* owner) {
	watchers.erase(owner);
}

ExecutionScope::ExecutionScope(IsolateEnvironment& env, std::shared_ptr<Execution> execution) :
	env{env}, previous{std::exchange(env.current_execution, std::move(execution))} {}

ExecutionScope::~ExecutionScope() {
	auto finished = std::exchange(env.current_execution, std::move(previous));
	env.SyncBackgroundTasks(finished);
}

} // namespace ivm
