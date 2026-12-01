export module isolated_vm:value.function_definitions;
import :transfer.accept;
import :transfer.visit;

namespace isolated_vm {
using namespace js;

template <class Result>
auto local_for_function::apply(const runtime_lock& lock, auto&& args) -> Result {
	using args_type = std::vector<local_of<>>;
	auto receiver = js::transfer_in_strict<local_of<>>(undefined{}, lock);
	auto argv = js::transfer_in_strict<args_type>(std::forward<decltype(args)>(args), lock);
	auto result = invoke(lock, receiver, argv);
	return js::transfer_out<Result>(result, lock);
}

template <class Result>
auto local_for_function::call(const runtime_lock& lock, auto&&... args) -> Result {
	using args_type = std::array<local_of<>, sizeof...(args) + 1>;
	auto argv = js::transfer_in_strict<args_type>(
		std::tuple_cat(
			std::tuple{undefined{}},
			std::forward_as_tuple(std::forward<decltype(args)>(args)...)
		),
		lock
	);
	auto result = invoke(lock, argv[ 0 ], std::span{argv}.subspan(1));
	return js::transfer_out<Result>(result, lock);
}

} // namespace isolated_vm
