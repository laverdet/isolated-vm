add_library(utility_js OBJECT)
find_package(Boost 1.83 REQUIRED)
target_compile_features(utility_js PUBLIC cxx_std_23)
target_link_libraries(utility_js PRIVATE Boost::boost)
if(WIN32)
	target_compile_definitions(utility_js PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Setup `#include "auto_js/[..]"`
target_include_directories(utility_js PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_sources(utility_js
	PRIVATE
		platform/cpu_clock.cc
		platform/mmap.cc
		platform/inplace_stop_token.cc
		platform/shared_library.cc
		platform/stack.cc
		platform/thread.cc
		platform/timer.cc
	PUBLIC FILE_SET CXX_MODULES FILES
		_module.cc
		boost.h.cc
		container/inplace_vector.cc
		container/mutable_priority_queue.cc
		container/sealed_map.cc
		container/segmented_priority_queue.cc
		container/tinker_queue.cc
		functional/bind.cc
		functional/c_function_ref.cc
		functional/elide.cc
		functional/flat_tuple.cc
		functional/function_ref.cc
		functional/functional.cc
		functional/invoke_regular.cc
		functional/move_only_function.cc
		memory/autorelease_pool.cc
		memory/comparator.cc
		memory/header_array.cc
		memory/memory.cc
		memory/noinit_allocator.cc
		meta/algorithm.cc
		platform/cpu_clock.h.cc
		platform/mmap.h.cc
		platform/format.cc
		platform/inplace_stop_token.h.cc
		platform/lockable.cc
		platform/shared_library.h.cc
		platform/stack.h.cc
		platform/stop_token.cc
		platform/thread.h.cc
		platform/timer.h.cc
		type_traits/function_traits.cc
		type_traits/transform.cc
		type_traits/type_of.cc
		type_traits/type_pack.cc
		type_traits/type_tag.cc
		type_traits/type_traits.cc
		utility/any.cc
		utility/array.cc
		utility/cast.cc
		utility/constant_wrapper.cc
		utility/covariant_value.cc
		utility/facade.cc
		utility/hash.cc
		utility/ranges.cc
		utility/sequence.cc
		utility/string/fixed_string.cc
		utility/string/transcode.cc
		utility/string/utility.cc
		utility/utility.cc
		utility/variant.cc
)
if(CMAKE_BUILD_TYPE STREQUAL Debug)
	target_sources(utility_js
		PRIVATE
			assertions.cc
	)
endif()
