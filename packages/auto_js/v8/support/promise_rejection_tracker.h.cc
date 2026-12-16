module;
#include <cassert>
export module v8_js:promise_rejection_tracker;
import :embedder_data_slot;
import :lock;
import std;

namespace js::iv8 {

// Track promise rejections and report those which didn't have a same-tick handler installed
export class promise_rejection_tracker : util::non_moveable {
	public:
		using handler_signature =
			auto(isolate_lock_witness lock, v8::Local<v8::Context> context, v8::Local<v8::Promise> promise) noexcept -> void;
		using handler_type = std::move_only_function<handler_signature>;
		explicit promise_rejection_tracker(isolate_lock_witness lock, auto embedder_field, handler_type report);

	private:
		auto flush(v8::Isolate* isolate) -> void;
		auto microtasks_completed_callback() -> util::c_function_ref<v8::MicrotasksCompletedCallbackWithData>;
		auto track(isolate_lock_witness lock, v8::PromiseRejectMessage message) -> void;

		template <auto& Index>
		static auto promise_reject_callback(v8::PromiseRejectMessage message) -> void;

		handler_type callback_;
		std::vector<v8::Global<v8::Promise>> promises_;
};

// ---

promise_rejection_tracker::promise_rejection_tracker(isolate_lock_witness lock, auto embedder_field, handler_type report) :
		callback_{std::move(report)} {
	constexpr static auto slot = isolate_embedder_data_slot<promise_rejection_tracker>{embedder_field};
	slot.set(lock.isolate(), this);
	lock.isolate()->SetPromiseRejectCallback(&promise_reject_callback<slot>);
}

template <auto& Slot>
auto promise_rejection_tracker::promise_reject_callback(v8::PromiseRejectMessage message) -> void {
	auto lock = isolate_lock_witness::make_witness(v8::Isolate::GetCurrent());
	auto& handler = *static_cast<promise_rejection_tracker*>(Slot.get(lock.isolate()));
	handler.track(lock, message);
}

} // namespace js::iv8
