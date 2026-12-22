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

auto reference_record::deref(js::iv8::context_lock_witness lock) const -> locals {
	switch (typeof_) {
		case js::typeof_kind::null: return {lock.context(), v8::Null(lock.isolate())};
		case js::typeof_kind::undefined: return {lock.context(), v8::Undefined(lock.isolate())};
		default: return {realm_->deref(lock), value_->deref(lock)};
	}
}

} // namespace backend_napi_v8
