module v8_js;
import :lock;
import :promise_rejection_tracker;
import std;
import util;
import v8;

namespace js::iv8 {

auto promise_rejection_tracker::flush(v8::Isolate* isolate) -> void {
	auto callback = microtasks_completed_callback();
	isolate->RemoveMicrotasksCompletedCallback(callback.function(), callback.data());
	auto promises = std::exchange(promises_, {});
	const auto handle_scope = v8::HandleScope{isolate};
	auto lock = isolate_lock_witness::make_witness(isolate);
	for (auto& entry : promises) {
		if (isolate->IsExecutionTerminating()) {
			return;
		}
		auto promise = entry.Get(isolate);
		auto realm = v8::Local<v8::Context>{};
		if (promise->GetCreationContext(isolate).ToLocal(&realm)) {
			const auto try_catch = v8::TryCatch{isolate};
			callback_(lock, realm, promise);
		}
	}
	// Reuse allocated storage if possible
	if (promises_.empty()) {
		promises_ = std::move(promises);
	}
}

auto promise_rejection_tracker::track(isolate_lock_witness lock, v8::PromiseRejectMessage message) -> void {
	auto promise = message.GetPromise();
	switch (message.GetEvent()) {
		case v8::PromiseRejectEvent::kPromiseRejectWithNoHandler:
			if (promises_.empty()) {
				auto callback = microtasks_completed_callback();
				lock.isolate()->AddMicrotasksCompletedCallback(callback.function(), callback.data());
			}
			promises_.emplace_back(lock.isolate(), promise);
			break;
		case v8::PromiseRejectEvent::kPromiseHandlerAddedAfterReject:

			if (
				auto ii = std::ranges::find_if(promises_, [ & ](const auto& entry) -> bool { return entry == promise; });
				ii != promises_.end()
			) {
				util::swap_and_pop(promises_, ii);
				if (promises_.empty()) {
					auto callback = microtasks_completed_callback();
					lock.isolate()->RemoveMicrotasksCompletedCallback(callback.function(), callback.data());
				}
			}
			break;
		default: break;
	}
}

auto promise_rejection_tracker::microtasks_completed_callback() -> util::c_function_ref<v8::MicrotasksCompletedCallbackWithData> {
	return util::c_function_ref<v8::MicrotasksCompletedCallbackWithData>{std::cw<&promise_rejection_tracker::flush>, *this};
}

} // namespace js::iv8
