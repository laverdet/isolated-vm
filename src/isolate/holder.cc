#include "holder.h"
#include "environment.h"
#include "execution.h"
#include "scheduler.h"
#include "util.h"
#include "lib/timer.h"
#include <utility>

namespace ivm {

void IsolateDisposeWait::IsolateDidDispose() {
	*is_disposed.write() = true;
	is_disposed.notify_all();
}

void IsolateDisposeWait::Join() {
	auto lock = is_disposed.read<true>();
	while (!*lock) {
		lock.wait();
	}
}

auto IsolateHolder::GetCurrent() -> std::shared_ptr<IsolateHolder> {
	return IsolateEnvironment::GetCurrentHolder();
}

auto IsolateHolder::Dispose() -> bool {
	auto ref = std::exchange(*isolate.write(), {});
	if (ref) {
		ref->Terminate();
		ref.reset();
		return true;
	} else {
		return false;
	}
}

void IsolateHolder::Release() {
	auto ref = std::exchange(*isolate.write(), {});
	ref.reset();
}

auto IsolateHolder::GetIsolate() -> std::shared_ptr<IsolateEnvironment> {
	return *isolate.read();
}

void IsolateHolder::ScheduleTask(std::unique_ptr<Runnable> task, bool run_inline, bool wake_isolate, bool handle_task) {
	auto ref = *isolate.read();
	if (ref) {
		if (run_inline && Executor::MayRunInlineTasks(*ref)) {
			task->Run();
			return;
		}
		auto lock = ref->scheduler->Lock();
		if (handle_task) {
			lock->handle_tasks.push(std::move(task));
		} else {
			lock->tasks.push(std::move(task));
		}
		if (wake_isolate) {
			lock->WakeIsolate(std::move(ref));
		}
	}
}

namespace {

class ForegroundTask final : public Runnable {
	public:
		ForegroundTask(std::unique_ptr<v8::Task> task, std::shared_ptr<Execution> execution) :
			task{std::move(task)}, execution{std::move(execution)} {}
		void Run() final {
			if (execution) {
				execution->Run([&]() { task->Run(); }, true);
			} else {
				task->Run();
			}
		}
	private:
		std::unique_ptr<v8::Task> task;
		std::shared_ptr<Execution> execution;
};

class ForegroundWake final : public Runnable {
	public:
		explicit ForegroundWake(std::weak_ptr<IsolateEnvironment> env) : env{std::move(env)} {}
		void Run() final {
			if (auto current = env.lock(); current && !current->terminated) {
				current->GetScheduler().Lock()->WakeIsolate(std::move(current));
			}
		}
	private:
		std::weak_ptr<IsolateEnvironment> env;
};

} // namespace

IsolateTaskRunner::IsolateTaskRunner(const std::shared_ptr<IsolateEnvironment>& isolate, std::weak_ptr<Execution> execution) :
	weak_env{isolate}, execution{std::move(execution)},
	default_runner{PlatformDelegate::GetForegroundTaskRunner(Executor::GetDefaultEnvironment().GetIsolate())} {}

// Methods for v8::TaskRunner
void IsolateTaskRunner::PostTaskImpl(std::unique_ptr<v8::Task> task, const v8::SourceLocation& location) {
	auto env = weak_env.lock();
	if (env && !env->terminated) {
		auto current_execution = execution.lock();
		if (!current_execution) {
			env->GetScheduler().Lock()->tasks.push(std::move(task));
			return;
		}
		env->GetScheduler().Lock()->tasks.push(std::make_unique<ForegroundTask>(std::move(task), std::move(current_execution)));
		if (auto runner = default_runner.lock()) {
			runner->PostTask(std::make_unique<ForegroundWake>(weak_env), location);
		}
	}
}

void IsolateTaskRunner::PostDelayedTaskImpl(std::unique_ptr<v8::Task> task, double delay_in_seconds, const v8::SourceLocation& /*location*/) {
	// wait_detached erases the type of the lambda into a std::function which must be
	// copyable. The unique_ptr is stored in a shared pointer so ownership can be handled correctly.
	auto shared_task = std::make_shared<std::unique_ptr<v8::Task>>(std::move(task));
	auto weak_env = this->weak_env;
	timer_t::wait_detached(static_cast<uint32_t>(delay_in_seconds * 1000), [shared_task, weak_env](void* next) {
		auto env = weak_env.lock();
		if (env) {
			// Don't wake the isolate, this will just run the next time the isolate is doing something
			env->GetScheduler().Lock()->tasks.push(std::move(*shared_task));
		}
		timer_t::chain(next);
	});
}

} // namespace ivm
