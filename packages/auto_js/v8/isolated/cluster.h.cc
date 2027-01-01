export module v8_js:isolated.cluster;
import :isolated.agent;
import :isolated.platform;
import :isolated.snapshot;
import :platform.thread_cache;
import boost;
import std;
import util;

namespace js::iv8::isolated {

// "Cluster" as described in the specification. Owns all isolated agents in a process.
export class cluster : util::non_moveable {
	public:
		using synchronize_collect = std::function_ref<auto()->void>;

		explicit cluster(synchronize_collect collect, unsigned concurrency) :
				platform_{isolated_platform::acquire(concurrency)},
				registry_{collect} {}
		~cluster();

		auto foreground_thread_cache() -> platform::thread_cache& {
			return platform_.get<isolated_platform>().foreground_thread_cache();
		}

		template <class Environment>
		auto make_agent(std::in_place_type_t<Environment> environment, behavior_params params, auto callback) -> void;
		auto make_snapshot_agent(
			external_references references,
			std::optional<snapshot_blob> cold,
			std::invocable<std::shared_ptr<snapshot_agent_storage>> auto callback
		) -> void;
		auto attach_host(agent_storage& storage, const std::shared_ptr<agent_host>& host) -> void;
		auto collect() -> void;
		auto release_agent_storage(std::shared_ptr<agent_storage> storage) -> void;
		auto retain_for_fatal(agent_storage& storage) -> void;

	private:
		using intrusive_no_size = boost::intrusive::constant_time_size<false>;
		using agent_storage_list_type = boost::intrusive::list<agent_storage, intrusive_no_size, agent_storage::intrusive_hook>;
		struct registry {
				explicit registry(synchronize_collect collect) : collect{collect} {}

				// Cleared by the destructor, after which it collects the orphans itself
				std::optional<synchronize_collect> collect;
				agent_storage_list_type agents;
				// Storage released on its own foreground thread, which can't join itself
				std::vector<std::shared_ptr<agent_storage>> orphans;
		};
		auto acquire_agent_storage(const util::thread::name_hint& thread_name) -> std::shared_ptr<agent_storage>;

		// Order matters
		platform::platform_handle platform_;
		util::lockable_with<registry, {.notifiable = true}> registry_;
};

// ---

template <class Environment>
auto cluster::make_agent(std::in_place_type_t<Environment> /*environment*/, behavior_params params, auto callback) -> void {
	auto storage = acquire_agent_storage(util::thread::name_hint{u8"v8: " + params.name.value_or(u8"foreground")});
	auto& runner = storage->foreground_runner();
	runner.schedule_client_task(
		[](
			util::inplace_stop_token /*stop_token*/,
			std::shared_ptr<agent_storage> storage,
			behavior_params params,
			auto callback
		) -> auto {
			auto host = std::make_shared<agent_host_of<Environment>>(std::move(storage), std::move(params));
			host->storage()->cluster().attach_host(*host->storage(), host);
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

auto cluster::make_snapshot_agent(
	external_references references,
	std::optional<snapshot_blob> cold,
	std::invocable<std::shared_ptr<snapshot_agent_storage>> auto callback
) -> void {
	foreground_thread_cache().request(
		platform::thread_cache::request_kind::hard,
		util::thread::name_hint{"v8: snapshot"},
		[ references = std::move(references),
			cold = std::move(cold),
			callback = std::move(callback) ](
			platform::runner_thread& /*thread*/
		) mutable -> void {
			auto completion = [ & ] -> auto {
				auto agent = snapshot_agent{std::move(references), std::move(cold)};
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
