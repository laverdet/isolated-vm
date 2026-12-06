export module v8_js:isolated.cluster;
import :isolated.agent;
import :isolated.platform;
import :isolated.snapshot;
import :platform.thread_cache;
import boost;
import std;
import util;

namespace js::iv8::isolated {

export class cluster {
	public:
		using synchronize_destroy = std::function_ref<auto(std::any)->void>;

		explicit cluster(synchronize_destroy destroy, unsigned concurrency) :
				destroy_{destroy},
				platform_{isolated_platform::acquire(concurrency)} {}

		auto foreground_thread_cache() -> platform::thread_cache& {
			return platform_.get<isolated_platform>().foreground_thread_cache();
		}

		template <class Environment>
		auto make_agent(std::type_identity<Environment> environment, behavior_params params, auto callback) -> void;
		auto make_snapshot_agent(external_references references, std::invocable<std::shared_ptr<snapshot_agent_storage>> auto callback) -> void;
		auto release_agent_storage(std::shared_ptr<agent_storage> storage) -> void;
		auto retain_for_fatal() -> void;

	private:
		using intrusive_no_size = boost::intrusive::constant_time_size<false>;
		using agent_storage_list_type = boost::intrusive::list<agent_storage, intrusive_no_size, agent_storage::intrusive_hook>;
		auto acquire_agent_storage() -> std::shared_ptr<agent_storage>;

		synchronize_destroy destroy_;
		util::lockable<agent_storage_list_type> agent_storage_;
		platform::platform_handle platform_;
};

// ---

template <class Environment>
auto cluster::make_agent(std::type_identity<Environment> /*environment*/, behavior_params params, auto callback) -> void {
	auto storage = acquire_agent_storage();
	auto& runner = storage->foreground_runner();
	runner.schedule_client_task(
		[](
			util::inplace_stop_token /*stop_token*/,
			std::shared_ptr<agent_storage> storage,
			behavior_params params,
			auto callback
		) -> auto {
			auto host = std::make_shared<agent_host_of<Environment>>(std::move(storage), std::move(params));
			auto isolate_lock = isolate_execution_lock{host->executor().isolate()};
			auto allocator_scope = iv8::transfer_allocator::scope{host->transfer_allocator()};
			auto lock = agent_lock_of{isolate_lock, *host};
			host->initialize_environment(lock);
			callback(lock, agent_handle_of{*host});
		},
		std::move(storage),
		std::move(params),
		std::move(callback)
	);
}

auto cluster::make_snapshot_agent(external_references references, std::invocable<std::shared_ptr<snapshot_agent_storage>> auto callback) -> void {
	foreground_thread_cache().request(
		platform::thread_cache::request_kind::hard,
		[ references = std::move(references), callback = std::move(callback) ](platform::runner_thread& /*thread*/) mutable -> void {
			auto completion = [ & ] -> auto {
				auto agent = snapshot_agent{std::move(references)};
				callback(agent.queue());
				return agent.run();
			}();
			if (completion) {
				completion();
			}
		}
	);
}

} // namespace js::iv8::isolated
