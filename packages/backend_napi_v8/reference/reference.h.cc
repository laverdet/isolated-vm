export module backend_napi_v8:reference;
import auto_js;
import std;
import v8_js;

namespace backend_napi_v8 {

// A `Reference`'s value in some realm. It does not name its agent; the host handle holds that, and
// the agent handle is in it.
export class reference_record {
	public:
		struct locals;

		[[nodiscard]] auto deref(js::iv8::context_lock_witness lock) const -> locals;

	protected:
		explicit reference_record(js::null_tag /*tag*/);
		explicit reference_record(js::undefined_tag /*tag*/);
		reference_record(js::typeof_kind type_of, js::iv8::shared_remote<v8::Context> realm, js::iv8::shared_remote<v8::Value> value);

		js::iv8::shared_remote<v8::Context> realm_;
		js::iv8::shared_remote<v8::Value> value_;
		js::typeof_kind typeof_;
};

struct reference_record::locals {
		v8::Local<v8::Context> realm;
		v8::Local<v8::Value> value;
};

} // namespace backend_napi_v8
