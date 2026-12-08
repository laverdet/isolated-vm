#pragma once
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <unordered_map>
#include <v8.h>

namespace ivm {

class ExternalCopy;
class IsolateEnvironment;
class IsolateHolder;
class timer_t;

class Execution : public std::enable_shared_from_this<Execution> {
	public:
		static auto New(IsolateEnvironment& env, uint32_t timeout_ms) -> std::shared_ptr<Execution>;
		~Execution();
		Execution(const Execution&) = delete;
		auto operator=(const Execution&) = delete;

		void Retain();
		void Release();
		void ReleaseKeepalive();
		void MarkTaskRunnerRequested() { task_runner_requested = true; }
		auto WasTaskRunnerRequested() const -> bool { return task_runner_requested; }
		void Run(const std::function<void()>& fn, bool finish_native_task = false);
		auto Remaining() const -> uint32_t;
		auto HasFailed() const -> bool;
		void Fail(std::shared_ptr<ExternalCopy> error);
		void FailTimeout();
		void Watch(const void* owner, std::function<void(std::shared_ptr<ExternalCopy>)> callback);
		void Unwatch(const void* owner);

	private:
		Execution(IsolateEnvironment& env, uint32_t timeout_ms);
		std::weak_ptr<IsolateEnvironment> env;
		std::weak_ptr<IsolateHolder> default_holder;
		std::weak_ptr<v8::TaskRunner> default_runner;
		std::chrono::steady_clock::time_point deadline;
		std::unique_ptr<timer_t> timer;
		std::atomic<bool> retained{false};
		bool task_runner_requested = false;
		std::shared_ptr<ExternalCopy> error;
		std::unordered_map<const void*, std::function<void(std::shared_ptr<ExternalCopy>)>> watchers;
};

class ExecutionScope {
	public:
		ExecutionScope(IsolateEnvironment& env, std::shared_ptr<Execution> execution);
		~ExecutionScope();
		ExecutionScope(const ExecutionScope&) = delete;
		auto operator=(const ExecutionScope&) = delete;

	private:
		IsolateEnvironment& env;
		std::shared_ptr<Execution> previous;
};

} // namespace ivm
