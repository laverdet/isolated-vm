export module napi_js:api.napi_scheduler;
import :api.threadsafe_function;
import nodejs;
import std;
import util;

namespace js::napi {

// Shareable napi scheduler via napi_threadsafe_function. This is a view of `napi_scheduler::storage`.
export class napi_scheduler {
	private:
		struct context;
		using task_type = std::move_only_function<auto(napi_env, napi_value) noexcept -> void>;
		using threadsafe_function_type = threadsafe_function_of<context, task_type>;

	public:
		class ref;
		class storage;

		napi_scheduler() = default;
		auto operator()(auto task, auto&&... args) const noexcept -> bool;
		explicit operator bool() const noexcept;
		auto decrement_ref(node_api_basic_env env) const -> void;
		auto increment_ref(node_api_basic_env env) const -> void;
		auto make_ref(node_api_basic_env env) const -> ref;

	private:
		explicit napi_scheduler(threadsafe_function_type fn) noexcept : fn_{std::move(fn)} {}

		struct context {
				auto operator()(napi_env env, napi_value value, task_type& task) noexcept -> void;
				int refs{};
		};

		threadsafe_function_type fn_;
};

// Owns the threadsafe function, and hands out `napi_scheduler` views of it
class napi_scheduler::storage : util::non_moveable {
	public:
		explicit storage(napi_env env);
		auto close(threadsafe_function_type::close_callback close) noexcept -> void;
		[[nodiscard]] auto scheduler() const noexcept -> auto& { return scheduler_; }

	private:
		threadsafe_function_type::storage storage_;
		napi_scheduler scheduler_;
};

// Reference to a scheduler which keeps the napi event loop alive. Can be passed between threads,
// the decrement_ref operation is scheduled.
class napi_scheduler::ref {
	public:
		ref(node_api_basic_env env, napi_scheduler scheduler);
		ref(ref&&) noexcept = default;
		~ref();
		auto operator*() const -> const napi_scheduler& { return scheduler_; }

	private:
		napi_scheduler scheduler_;
};

// An environment with an uv loop and scheduler
export class napi_schedulable : util::non_copyable {
	public:
		explicit napi_schedulable(napi_env env) : scheduler_{env} {}
		[[nodiscard]] auto scheduler() const noexcept -> auto& { return scheduler_.scheduler(); }
		[[nodiscard]] auto scheduler_storage() noexcept -> auto& { return scheduler_; }

	private:
		napi_scheduler::storage scheduler_;
};

// ---

auto napi_scheduler::operator()(auto task, auto&&... args) const noexcept -> bool {
	return fn_(
		[ task = std::move(task),
			... args = std::forward<decltype(args)>(args) ](
			napi_env env,
			napi_value value
		) mutable noexcept -> void {
			task(env, value, std::move(args)...);
		}
	);
}

} // namespace js::napi
