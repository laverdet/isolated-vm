module backend_napi_v8;
import :reference;

namespace backend_napi_v8 {

reference_record::reference_record(js::null_tag /*tag*/) :
		typeof_{js::typeof_kind::null} {}

reference_record::reference_record(js::undefined_tag /*tag*/) :
		typeof_{js::typeof_kind::undefined} {}

reference_record::reference_record(
	js::typeof_kind type_of,
	js::iv8::shared_remote<v8::Context> realm,
	js::iv8::shared_remote<v8::Value> value
) :
		realm_{std::move(realm)},
		value_{std::move(value)},
		typeof_{type_of} {}

reference_record::reference_record(
	const js::iv8::remote_handle_lock& lock,
	js::iv8::shared_remote<v8::Context> realm,
	v8::Local<v8::Value> value
) :
		reference_record{[ & ] -> reference_record {
			const auto type_of = js::iv8::typeof_of(lock.witness(), value);
			switch (type_of) {
				case js::typeof_kind::null:
					return reference_record{js::null_tag{}};
				case js::typeof_kind::undefined:
					return reference_record{js::undefined_tag{}};
				default:
					return reference_record{type_of, std::move(realm), js::iv8::make_shared_remote(lock, value)};
			}
		}()} {}

} // namespace backend_napi_v8
