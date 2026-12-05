export module napi_js:transfer_list;
import :lock;
import :support.host;
import :utility;
import :value;
import std;
import util;

namespace js::napi {

// Transfer delegate for `ArrayBuffer`
export class array_buffer_transfer {
	public:
		array_buffer_transfer(environment_lock_witness lock, std::vector<local_of<>>& entries) :
				lock_{lock},
				buffers_{
					entries,
					[ & ](napi_value value) -> std::optional<local_of<array_buffer_tag>> {
						if (is_object_array_buffer(napi_env{lock}, local_of<object_tag>::from(value))) {
							return local_of<array_buffer_tag>::from(value);
						} else {
							return std::nullopt;
						}
					}
				} {}

		template <class Visit, class Accept>
		auto operator()(local_of<array_buffer_tag> subject, Visit& visit, const Accept& accept) {
			static_assert(js::accept_allows_throw<Accept>);
			auto claim_out = [ & ](local_of<array_buffer_tag> handle) -> accept_target_t<Accept> {
				auto value = value_of{lock_, handle};
				auto transfer_buffer = [ & ] -> auto {
					auto buffer = js::transferred_value{
						napi_value{handle},
						[ & ] -> js::array_buffer {
							// Steal the backing store when the host exposes it, otherwise copy the contents
							if (auto backing_store = maybe_array_buffer_get_backing_store(local_of{value})) {
								auto block = js::data_block{value.byte_length(), *std::move(backing_store)};
								return js::array_buffer{std::move(block)};
							} else {
								return js::array_buffer{std::span<std::byte>{value}};
							}
						}(),
					};
					return buffer;
				};
				return accept(array_buffer_tag{}, visit, transfer_buffer());
			};
			// nb: Detached in `finalize`, so a view of this buffer visited later still reads its length
			return buffers_.claim(subject, claim_out);
		}

		auto finalize() -> void {
			buffers_.finalize([ & ](local_of<array_buffer_tag> entry) -> void {
				value_of{lock_, entry}.detach();
			});
		}

	private:
		environment_lock_witness lock_;
		js::transferee_subject_list<util::str<u"ArrayBuffer">, local_of<array_buffer_tag>, addressof_equal> buffers_;
};

// Napi 'transferList' delegate
export template <class... Delegates>
auto transfer_list(const auto& lock, value_of<list_tag> list) {
	auto entries = list ? std::vector{std::from_range, list.values()} : std::vector<local_of<>>{};
	auto delegate = js::visitor_delegate_of{Delegates{lock, entries}...};
	if (!entries.empty()) {
		throw js::type_error{u"Transfer list contains unknown value"};
	}
	return delegate;
}

} // namespace js::napi
