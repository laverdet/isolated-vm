module v8_js;
import :isolated.memory_policy;

namespace js::iv8::isolated {

// `kMaxSizeInHeap`
constexpr std::size_t typed_array_max_size_in_heap = 64;

// memory_policy::none::allocator
class memory_policy::none::allocator final : public memory_policy::allocator {
	public:
		auto Allocate(std::size_t length) -> void* final;
		auto AllocateUninitialized(std::size_t length) -> void* final;
		auto Free(void* data, std::size_t length) -> void final;
		[[nodiscard]] auto acquire_external(std::size_t /*bytes*/) -> bool final { return true; }
		[[nodiscard]] auto reserve(std::size_t /*bytes*/) -> bool final { return true; }
		auto release_external(std::size_t /*bytes*/) -> void final {}
};

auto memory_policy::none::allocator::Allocate(std::size_t length) -> void* {
	// NOLINTNEXTLINE(cppcoreguidelines-no-malloc)
	return std::calloc(length, 1);
}

auto memory_policy::none::allocator::AllocateUninitialized(std::size_t length) -> void* {
	// NOLINTNEXTLINE(cppcoreguidelines-no-malloc)
	return std::malloc(length);
}

auto memory_policy::none::allocator::Free(void* data, std::size_t /*length*/) -> void {
	// NOLINTNEXTLINE(cppcoreguidelines-no-malloc)
	std::free(data);
}

// memory_policy::none
auto memory_policy::none::make_create_params() -> create_params {
	return {
		.allocator = std::make_shared<allocator>(),
		.constraints = {},
	};
}

// memory_policy::limited::allocator
// TODO: Resizable array buffers and wasm memory are allocated through `GetPageAllocator` and are
// not accounted for.
class memory_policy::limited::allocator final : public memory_policy::allocator {
	public:
		explicit allocator(std::size_t memory_limit) : memory_limit_{memory_limit} {}
		auto initialize(executor& executor) -> void;
		auto disposed() -> void;

		// v8::ArrayBuffer::Allocator
		auto Allocate(std::size_t length) -> void* final {
			// NOLINTNEXTLINE(cppcoreguidelines-no-malloc)
			return account(length, [ & ] -> void* { return std::calloc(length, 1); });
		}

		auto AllocateUninitialized(std::size_t length) -> void* final {
			// NOLINTNEXTLINE(cppcoreguidelines-no-malloc)
			return account(length, [ & ] -> void* { return std::malloc(length); });
		}

		auto Free(void* data, std::size_t length) -> void final {
			// NOLINTNEXTLINE(cppcoreguidelines-no-malloc)
			std::free(data);
			release_external(length);
		}

		// transfer_allocator
		[[nodiscard]] auto acquire_external(std::size_t bytes) -> bool final;
		[[nodiscard]] auto reserve(std::size_t bytes) -> bool final;
		auto release_external(std::size_t bytes) -> void final;

	private:
		auto account(std::size_t length, std::invocable auto function) -> void* {
			// v8 materializes the backing store of a small typed array through the allocator and aborts
			// the process if that fails, so these are never refused.
			if (length > typed_array_max_size_in_heap && !fits(length)) {
				return nullptr;
			}
			auto* result = function();
			if (result != nullptr) {
				add_external(length);
			}
			return result;
		}

		[[nodiscard]] auto fits(std::size_t bytes) const -> bool;
		[[nodiscard]] auto fits_or_collect(std::size_t bytes) -> bool;
		auto add_external(std::size_t bytes) -> void;
		auto gc_epilogue(v8::Isolate* isolate, v8::GCType type, v8::GCCallbackFlags flags) -> void;
		[[nodiscard]] auto near_heap_limit_callback(std::size_t current_heap_limit, std::size_t initial_heap_limit) const -> std::size_t;

		executor* executor_ = nullptr;
		std::size_t memory_limit_;
		// used heap size as of the last gc
		std::size_t heap_size_ = 0;
		// heap size `reserve`d since the last gc
		std::size_t pending_ = 0;
		// heap size `reserve`d before the last gc, which may have been allocated after it
		std::size_t reserved_ = 0;
		// live array buffer backing store & externalized string size
		std::atomic<std::size_t> external_ = 0;
};

auto memory_policy::limited::allocator::initialize(executor& executor) -> void {
	executor_ = &executor;
	auto* isolate = executor.isolate();
	auto near_heap_limit = util::c_function_ref<v8::NearHeapLimitCallback>{std::cw<&allocator::near_heap_limit_callback>, *this};
	isolate->AddNearHeapLimitCallback(near_heap_limit.function(), near_heap_limit.data());
	isolate->AutomaticallyRestoreInitialHeapLimit();
	auto gc_epilogue = util::c_function_ref<v8::Isolate::GCCallbackWithData>{std::cw<&allocator::gc_epilogue>, *this};
	isolate->AddGCEpilogueCallback(gc_epilogue.function(), gc_epilogue.data(), v8::GCType::kGCTypeAll);
	v8::HeapStatistics heap;
	isolate->GetHeapStatistics(&heap);
	heap_size_ = heap.used_heap_size();
}

auto memory_policy::limited::allocator::disposed() -> void {
	executor_ = nullptr;
}

auto memory_policy::limited::allocator::reserve(std::size_t bytes) -> bool {
	if (fits_or_collect(bytes)) {
		pending_ += bytes;
		return true;
	} else {
		return false;
	}
}

auto memory_policy::limited::allocator::acquire_external(std::size_t bytes) -> bool {
	if (fits_or_collect(bytes)) {
		add_external(bytes);
		return true;
	} else {
		return false;
	}
}

auto memory_policy::limited::allocator::release_external(std::size_t bytes) -> void {
	external_.fetch_sub(bytes, std::memory_order_relaxed);
}

auto memory_policy::limited::allocator::fits(std::size_t bytes) const -> bool {
	return heap_size_ + pending_ + reserved_ + external_.load(std::memory_order_relaxed) + bytes <= memory_limit_;
}

auto memory_policy::limited::allocator::fits_or_collect(std::size_t bytes) -> bool {
	if (executor_->is_terminated()) {
		return false;
	} else if (fits(bytes)) {
		return true;
	} else {
		executor_->isolate()->LowMemoryNotification();
		if (fits(bytes)) {
			return true;
		} else {
			// Over the memory limit, same as when the heap runs out
			std::ignore = executor_->terminate();
			return false;
		}
	}
}

auto memory_policy::limited::allocator::add_external(std::size_t bytes) -> void {
	external_.fetch_add(bytes, std::memory_order_relaxed);
}

auto memory_policy::limited::allocator::gc_epilogue(v8::Isolate* isolate, v8::GCType /*type*/, v8::GCCallbackFlags /*flags*/) -> void {
	v8::HeapStatistics heap;
	isolate->GetHeapStatistics(&heap);
	heap_size_ = heap.used_heap_size();
	reserved_ = std::exchange(pending_, 0);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
auto memory_policy::limited::allocator::near_heap_limit_callback(std::size_t current_heap_limit, std::size_t /*initial_heap_limit*/) const -> std::size_t {
	// v8 also invokes this callback before a last resort collection, which it performs whenever the
	// allocator refuses a backing store, so the decision is made on actual usage.
	auto* isolate = v8::Isolate::GetCurrent();
	v8::HeapStatistics heap;
	isolate->GetHeapStatistics(&heap);
	if (heap.used_heap_size() + external_.load(std::memory_order_relaxed) > memory_limit_) {
		std::ignore = executor_->terminate();
	}
	// Increase heap limit 80mb at a time. Experimentally derived.
	return current_heap_limit + (80 << 20);
}

// memory_policy::limited
memory_policy::limited::limited(std::size_t memory_limit_bytes) :
		memory_limit_{memory_limit_bytes},
		allocator_{std::make_shared<allocator>(memory_limit_bytes)} {}

auto memory_policy::limited::initialize(executor& executor) -> void {
	allocator_->initialize(executor);
}

auto memory_policy::limited::disposed() -> void {
	allocator_->disposed();
}

auto memory_policy::limited::make_create_params() -> create_params {
	v8::ResourceConstraints constraints{};
	constraints.ConfigureDefaultsFromHeapSize(0, memory_limit_);
	return {
		.allocator = allocator_,
		.constraints = constraints,
	};
}

} // namespace js::iv8::isolated
