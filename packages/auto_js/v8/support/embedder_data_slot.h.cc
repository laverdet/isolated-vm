module;
#include <cassert>
export module v8_js:embedder_data_slot;
import std;
import util;
import v8;
import :lock;

namespace js::iv8 {

// Per-isolate embedder data slot helper
template <class Type>
class isolate_embedder_data_slot {
	public:
		constexpr explicit isolate_embedder_data_slot(unsigned slot) : slot_{slot} {}

		[[nodiscard]] constexpr auto get(v8::Isolate* isolate) const -> Type* {
			assert(v8::Isolate::GetNumberOfDataSlots() > slot_);
			return static_cast<Type*>(isolate->GetData(slot_));
		}

		constexpr auto set(v8::Isolate* isolate, Type* data) const -> void {
			assert(v8::Isolate::GetNumberOfDataSlots() > slot_);
			isolate->SetData(slot_, data);
		}

	private:
		unsigned slot_;
};

// Per-context embedder data slot helper
export template <std::derived_from<v8::Data> Type = v8::Data>
class context_embedder_data_slot {
	public:
		constexpr explicit context_embedder_data_slot(unsigned slot) : slot_{slot} {}
		constexpr explicit operator unsigned() const noexcept { return slot_; }

		[[nodiscard]] auto get(v8::Local<v8::Context> context) const -> v8::Local<Type> {
			assert(context->GetNumberOfEmbedderDataFields() > unsigned{*this});
			return context->GetEmbedderDataV2(unsigned{*this}).As<Type>();
		}

		auto set(v8::Local<v8::Context> context, v8::Local<Type> data) const -> void {
			assert(context->GetNumberOfEmbedderDataFields() > unsigned{*this});
			context->SetEmbedderDataV2(unsigned{*this}, data);
		}

		template <class... Slots>
		static auto allocate(isolate_lock_witness lock, const std::tuple<Slots...>& slots, v8::Local<v8::Context> context) -> void {
			constexpr auto max = util::overloaded{
				[](auto left, auto right) -> auto { return std::max(left, right); },
				[](this auto& max, auto left, auto... rest) -> auto { return max(left, max(rest...)); },
			};
			auto [... slot ] = slots;
			auto size = max(unsigned{slot}...) + 1;
			if (context->GetNumberOfEmbedderDataFields() < size) {
				context->SetEmbedderDataV2(size - 1, v8::Undefined(lock.isolate()));
			}
		}

	private:
		unsigned slot_;
};

} // namespace js::iv8
