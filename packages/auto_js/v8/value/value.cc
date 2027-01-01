export module v8_js:value;
export import :array_buffer;
export import :array;
export import :external;
export import :fixed_array;
export import :function;
export import :map;
export import :object;
export import :primitive;
export import :value.tag;

namespace js {

#if V8_EMBEDDED
// `v8::HeapStatistics` as a plain object, in the shape of nodejs' `v8.getHeapStatistics()`
template <>
struct struct_properties<v8::HeapStatistics> {
		using heap_statistics = v8::HeapStatistics;
		constexpr static auto properties = js::struct_template{
			js::struct_accessor{util::str<"externalMemory">, util::cast_projection<double>(&heap_statistics::external_memory)},
			js::struct_accessor{util::str<"heapSizeLimit">, util::cast_projection<double>(&heap_statistics::heap_size_limit)},
			js::struct_accessor{util::str<"mallocedMemory">, util::cast_projection<double>(&heap_statistics::malloced_memory)},
			js::struct_accessor{util::str<"numberOfDetachedContexts">, util::cast_projection<double>(&heap_statistics::number_of_detached_contexts)},
			js::struct_accessor{util::str<"numberOfNativeContexts">, util::cast_projection<double>(&heap_statistics::number_of_native_contexts)},
			js::struct_accessor{util::str<"peakMallocedMemory">, util::cast_projection<double>(&heap_statistics::peak_malloced_memory)},
			js::struct_accessor{util::str<"totalAvailableSize">, util::cast_projection<double>(&heap_statistics::total_available_size)},
			js::struct_accessor{util::str<"totalGlobalHandlesSize">, util::cast_projection<double>(&heap_statistics::total_global_handles_size)},
			js::struct_accessor{util::str<"totalHeapSize">, util::cast_projection<double>(&heap_statistics::total_heap_size)},
			js::struct_accessor{util::str<"totalHeapSizeExecutable">, util::cast_projection<double>(&heap_statistics::total_heap_size_executable)},
			js::struct_accessor{util::str<"totalPhysicalSize">, util::cast_projection<double>(&heap_statistics::total_physical_size)},
			js::struct_accessor{util::str<"usedGlobalHandlesSize">, util::cast_projection<double>(&heap_statistics::used_global_handles_size)},
			js::struct_accessor{util::str<"usedHeapSize">, util::cast_projection<double>(&heap_statistics::used_heap_size)},
		};
};
#endif

} // namespace js
