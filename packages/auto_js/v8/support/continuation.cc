module;
#include <v8_js/version.h>
export module v8_js:continuation;
import :lock;
import util;
import v8;

namespace js::iv8 {

// `[Get|Set]ContinuationPreservedEmbedderData` originally took `Local<Value>`. `Local<Data>` variants
// were added with a `V2` suffix, and later the unsuffixed functions were updated to match.
auto get_continuation_preserved_embedder_data(v8::Isolate* isolate) -> v8::Local<v8::Data> {
#if V8_HAS_CONTINUATION_DATA
	return isolate->GetContinuationPreservedEmbedderData();
#elif V8_HAS_CONTINUATION_DATA_V2
	return isolate->GetContinuationPreservedEmbedderDataV2();
#else
	return isolate->GetContinuationPreservedEmbedderData();
#endif
}

auto set_continuation_preserved_embedder_data(v8::Isolate* isolate, v8::Local<v8::Data> data) -> void {
#if V8_HAS_CONTINUATION_DATA
	isolate->SetContinuationPreservedEmbedderData(data);
#elif V8_HAS_CONTINUATION_DATA_V2
	isolate->SetContinuationPreservedEmbedderDataV2(data);
#else
	isolate->SetContinuationPreservedEmbedderData(data.As<v8::Value>());
#endif
}

// Replaces the isolate's continuation-preserved embedder data for the duration of the scope.
export class continuation_scope : util::non_moveable {
	public:
		continuation_scope(isolate_lock_witness lock, v8::Local<v8::Data> data) :
				isolate_{lock.isolate()},
				previous_{get_continuation_preserved_embedder_data(isolate_)} {
			set_continuation_preserved_embedder_data(isolate_, data);
		}

		~continuation_scope() {
			set_continuation_preserved_embedder_data(isolate_, previous_);
		}

	private:
		v8::Isolate* isolate_;
		v8::Local<v8::Data> previous_;
};

} // namespace js::iv8
