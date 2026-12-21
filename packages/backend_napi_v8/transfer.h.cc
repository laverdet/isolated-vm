export module backend_napi_v8:transfer;
import :reference.transfer;

namespace backend_napi_v8 {

// Accept argument for a value which may hold host objects
constexpr auto accept_host_objects = js::acceptor_delegate_of{reference_acceptor{}};

// Promise dispatch which transfers a value, which may hold host objects, into nodejs
constexpr auto resolve_with_host_objects = [](const environment::lock& lock, auto value) -> auto {
	return js::forward{js::transfer_in_strict<napi_value>(std::move(value), lock, accept_host_objects)};
};

// Transfers a value out of the host, claiming listed transferables and host objects
template <class Type>
auto transfer_from_host(const environment::lock& lock, auto subject, js::napi::value_of<js::list_tag> transfer = {}) -> Type {
	auto delegate = js::visitor_delegate_of{
		js::napi::transfer_list<js::napi::array_buffer_transfer>(lock, transfer),
		host_reference_transfer{},
	};
	return delegate.with([ & ](auto& delegate) -> Type {
		return js::transfer_out<Type>(subject, lock, delegate);
	});
}

// Transfers a value out of the agent, claiming listed transferables and host objects
template <class Type>
auto transfer_from_agent(const realm_scope& lock, auto subject, js::iv8::value_of<js::list_tag> transfer = {}) -> Type {
	auto delegate = js::visitor_delegate_of{
		js::iv8::transfer_list<js::iv8::array_buffer_transfer>(lock, transfer),
		agent_reference_transfer{lock},
	};
	return delegate.with([ & ](auto& delegate) -> Type {
		return js::transfer_out<Type>(subject, lock, delegate);
	});
}

// Transfers a value out of the agent directly into the host.
auto transfer_agent_to_host(
	const environment::lock& host_lock,
	const realm_scope& lock,
	auto subject,
	js::iv8::value_of<js::list_tag> transfer = {}
) -> napi_value {
	auto delegate = js::visitor_delegate_of{
		js::iv8::transfer_list<js::iv8::array_buffer_transfer>(lock, transfer),
		agent_reference_transfer{lock},
	};
	return delegate.with([ & ](auto& delegate) -> napi_value {
		return js::transfer<napi_value>(subject, std::forward_as_tuple(lock, delegate), std::forward_as_tuple(host_lock, accept_host_objects));
	});
}

} // namespace backend_napi_v8
