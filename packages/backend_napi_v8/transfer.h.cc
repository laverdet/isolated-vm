export module backend_napi_v8:transfer;
import :module_;
import :module_.agent;
import :reference.agent;
import :reference.host;
import :script.agent;
import :script.host;

namespace backend_napi_v8 {

// Claims a host object found by a visitor delegate as a `util::any` holding its host handle
template <class Host>
auto claim_host_object(auto subject, Host handle, auto& visit, const auto& accept) {
	auto claim = [ & ] -> auto {
		return js::transferred_value{subject, util::any{std::in_place_type<Host>, std::move(handle)}};
	};
	return accept(js::host_object_tag{}, visit, claim());
}

// Visitor delegate which claims nodejs instances of `Host`
template <class Host>
struct host_object_visitor_delegate {
		auto operator()(js::napi::local_of<js::object_tag> subject, auto& visit, const auto& accept) {
			auto* handle = js::napi::value_of{visit.lock(), subject}.try_cast(std::type_identity<Host>{});
			return handle == nullptr
				? std::nullopt
				: std::optional{claim_host_object(napi_value{subject}, *handle, visit, accept)};
		}

		constexpr auto finalize() -> void {}
};

// Visitor delegate which claims agent instances of `Agent` as their `Host` handle. The agent is
// attached here, since an agent handle doesn't hold one to itself.
template <class Agent, class Host>
class agent_object_visitor_delegate {
	public:
		explicit agent_object_visitor_delegate(const realm_scope& lock) : lock_{lock} {}

		auto operator()(v8::Local<v8::Object> subject, auto& visit, const auto& accept) {
			const realm_scope& lock = lock_;
			auto* handle = js::iv8::value_of<js::object_tag>{visit.witness(), subject}.try_cast(std::type_identity<Agent>{});
			return handle == nullptr
				? std::nullopt
				: std::optional{[ & ] -> auto {
						auto host = [ & ] { return Host{agent_handle{*lock}, lock, handle->deref_out(lock)}; };
						return claim_host_object(v8::Local<v8::Data>{subject}, host(), visit, accept);
					}()};
		}

		constexpr auto finalize() -> void {}

	private:
		std::reference_wrapper<const realm_scope> lock_;
};

// Acceptor delegate which accepts type-erased `util::any` handles of `Host` as nodejs instances of
// `Host`
template <class Host>
struct host_object_acceptor_delegate {
		template <util::decays_to<util::any> Subject>
		auto operator()(Subject&& subject, const environment::lock& lock) const {
			return subject.type() == util::type_tag::of<Host>()
				? std::optional{Host::class_template(lock)->construct(lock, std::forward<Subject>(subject).template cast<Host>())}
				: std::nullopt;
		}

		template <class Subject>
		auto operator()(js::transferred_value<Subject, util::any> subject, const environment::lock& lock) const {
			return (*this)(*std::move(subject), lock);
		}
};

// Acceptor delegate which accepts type-erased `util::any` handles of `Host` as agent instances of
// `Agent`
template <class Host, class Agent>
struct agent_object_acceptor_delegate {
		template <util::decays_to<util::any> Subject>
		auto operator()(Subject&& subject, const realm_scope& lock) const {
			return subject.type() == util::type_tag::of<Host>()
				? std::optional{[ & ] -> auto {
						auto host = std::forward<Subject>(subject).template cast<Host>();
						return Agent::class_template(lock)->construct(lock, Agent{lock, host.deref_in(lock)});
					}()}
				: std::nullopt;
		}

		template <class Subject>
		auto operator()(js::transferred_value<Subject, util::any> subject, const realm_scope& lock) const {
			return (*this)(*std::move(subject), lock);
		}
};

// Accept argument for a value which may hold host objects, accepted into nodejs
constexpr auto accept_into_host = js::acceptor_delegate_of{
	host_object_acceptor_delegate<host_module_handle>{},
	host_object_acceptor_delegate<host_reference_handle>{},
	host_object_acceptor_delegate<host_script_handle>{},
};

// Accept argument for a value which may hold host objects, accepted into the agent
constexpr auto accept_into_agent = js::acceptor_delegate_of{
	agent_object_acceptor_delegate<host_module_handle, agent_module_handle>{},
	agent_object_acceptor_delegate<host_reference_handle, agent_reference_handle>{},
	agent_object_acceptor_delegate<host_script_handle, agent_script_handle>{},
};

// Promise dispatch which transfers a value, which may hold host objects, into nodejs
constexpr auto resolve_with_host_objects = [](const environment::lock& lock, auto value) -> auto {
	return js::forward{js::transfer_in_strict<napi_value>(std::move(value), lock, accept_into_host)};
};

// Visitor delegate which claims listed transferables and host objects out of the agent
auto agent_visitor_delegate(const realm_scope& lock, js::iv8::value_of<js::list_tag> transfer) {
	return js::visitor_delegate_of{
		js::iv8::transfer_list<js::iv8::array_buffer_transfer>(lock, transfer),
		agent_object_visitor_delegate<agent_module_handle, host_module_handle>{lock},
		agent_object_visitor_delegate<agent_reference_handle, host_reference_handle>{lock},
		agent_object_visitor_delegate<agent_script_handle, host_script_handle>{lock},
	};
}

// Transfers a value out of the host, claiming listed transferables and host objects
template <class Type>
auto transfer_from_host(const environment::lock& lock, auto subject, js::napi::value_of<js::list_tag> transfer = {}) -> Type {
	auto delegate = js::visitor_delegate_of{
		js::napi::transfer_list<js::napi::array_buffer_transfer>(lock, transfer),
		host_object_visitor_delegate<host_module_handle>{},
		host_object_visitor_delegate<host_reference_handle>{},
		host_object_visitor_delegate<host_script_handle>{},
	};
	return delegate.with([ & ](auto& delegate) -> Type {
		return js::transfer_out<Type>(subject, lock, delegate);
	});
}

// Transfers a value out of the agent, claiming listed transferables and host objects
template <class Type>
auto transfer_from_agent(const realm_scope& lock, auto subject, js::iv8::value_of<js::list_tag> transfer = {}) -> Type {
	auto delegate = agent_visitor_delegate(lock, transfer);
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
	auto delegate = agent_visitor_delegate(lock, transfer);
	return delegate.with([ & ](auto& delegate) -> napi_value {
		return js::transfer<napi_value>(subject, std::forward_as_tuple(lock, delegate), std::forward_as_tuple(host_lock, accept_into_host));
	});
}

} // namespace backend_napi_v8
