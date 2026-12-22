export module backend_napi_v8:reference.transfer;
import :reference.agent;
import :reference.host;

namespace backend_napi_v8 {

// Claims a reference found by a visitor delegate as a `std::any` holding a `host_reference_handle`,
// which names the agent that owns the value.
auto claim_reference(auto subject, host_reference_handle reference, auto& visit, const auto& accept) {
	auto value = std::any{std::move(reference)};
	return accept(js::host_object_tag{}, visit, js::transferred_value{subject, value});
}

// Visitor delegate which claims nodejs `Reference` instances
class host_reference_transfer {
	public:
		auto operator()(js::napi::local_of<js::object_tag> subject, auto& visit, const auto& accept) {
			auto* reference = js::napi::value_of{visit.lock(), subject}.try_cast(std::type_identity<host_reference_handle>{});
			return reference == nullptr
				? std::nullopt
				: std::optional{claim_reference(napi_value{subject}, *reference, visit, accept)};
		}

		constexpr auto finalize() -> void {}
};

// Visitor delegate which claims agent `Reference` instances. The agent is attached here, since the
// agent handle doesn't hold one to itself.
class agent_reference_transfer {
	public:
		explicit agent_reference_transfer(const realm_scope& lock) :
				lock_{lock} {}

		auto operator()(v8::Local<v8::Object> subject, auto& visit, const auto& accept) {
			auto* reference = js::iv8::value_of<js::object_tag>{visit.witness(), subject}.try_cast(std::type_identity<agent_reference_handle>{});
			return reference == nullptr
				? std::nullopt
				: std::optional{[ & ] -> auto {
						auto ref = [ & ] { return host_reference_handle{agent_handle{*lock_.get()}, lock_, reference->deref(lock_)}; };
						return claim_reference(v8::Local<v8::Data>{subject}, ref(), visit, accept);
					}()};
		};

		constexpr auto finalize() -> void {}

	private:
		std::reference_wrapper<const realm_scope> lock_;
};

// Acceptor delegate which accepts type-erased `std::any` handles as instances of the receiving
// side's `Reference` class, host or agent. A reference only enters the agent which owns it.
struct reference_acceptor {
		// Transferred through an intermediate `js::value_t`, which has already unwrapped the claim
		auto operator()(util::decays_to<std::any> auto&& subject, const auto& lock) const {
			auto* reference = std::any_cast<host_reference_handle>(&subject);
			return reference == nullptr
				? std::nullopt
				: std::optional{[ & ] -> auto {
						auto handle = std::forward_like<decltype(subject)>(*reference);
						if constexpr (requires { host_reference_handle::class_template(lock); }) {
							return host_reference_handle::class_template(lock)->construct(lock, std::move(handle));
						} else {
							handle.check_agent(lock);
							return agent_reference_handle::class_template(lock)->construct(lock, agent_reference_handle{lock, handle});
						}
					}()};
		}

		// Transferred directly from the claiming visitor delegate
		template <class Subject>
		auto operator()(js::transferred_value<Subject, std::any> subject, const auto& lock) const {
			return (*this)(*std::move(subject), lock);
		}
};

} // namespace backend_napi_v8
