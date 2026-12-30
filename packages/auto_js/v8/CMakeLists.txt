# Locate dependencies
find_package_from_npm(@auto_js/v8_exports AS @auto_js/${AUTO_JS_PREFIX}v8_exports PROPAGATE google_v8)
find_package_from_npm(@auto_js/js AS @auto_js/${AUTO_JS_PREFIX}js PROPAGATE auto_js)

# Initialize target [v8_js or v8_isolated_js]
set(v8_js ${AUTO_JS_PREFIX}v8_js)
add_library(${v8_js} STATIC)
set_npm_package_properties(@auto_js/v8 auto_js v8_js)
target_compile_features(${auto_js} PUBLIC cxx_std_23)

# Link dependencies
target_link_libraries(${v8_js} PRIVATE ${auto_js} utility_js)
target_link_libraries(${v8_js} PUBLIC ${google_v8})

# Common sources (nodejs + iv8::isolated)
target_sources(${v8_js}
	PRIVATE
		handle/remote.cc
		support/error.cc
		support/lock.cc
		support/recovery.cc
		support/promise_rejection_tracker.cc
		transfer/accept.cc
		transfer/transfer_allocator.cc
		value/array_buffer.cc
		value/array.cc
		value/fixed_array.cc
		value/map.cc
		value/object.cc
		value/primitive.cc
		value/typeof_of.cc
	PUBLIC FILE_SET CXX_MODULES FILES
		_module.cc
		container/hash.cc
		container/weak_map.cc
		handle/collected_handle.cc
		handle/remote.h.cc
		handle/value_of.cc
		handle/wrappable.h.cc
		support/callback_storage.cc
		support/callback.cc
		support/class_template_storage.cc
		support/continuation.cc
		support/embedder_data_slot.h.cc
		support/error.h.cc
		support/lock.h.cc
		support/promise_rejection_tracker.h.cc
		support/recovery.h.cc
		support/unmaybe.cc
		transfer/accept.h.cc
		transfer/transfer_allocator.h.cc
		transfer/transfer_list.cc
		transfer/visit.cc
		value/array_buffer.h.cc
		value/array.h.cc
		value/callback_info.cc
		value/class.cc
		value/class.h.cc
		value/external.h.cc
		value/fixed_array.h.cc
		value/function.cc
		value/function.h.cc
		value/handle.cc
		value/map.h.cc
		value/object.h.cc
		value/primitive.h.cc
		value/tag.cc
		value/typeof_of.h.cc
		value/value.cc
)

# iv8::isolated sources
if(v8_js STREQUAL isolated_v8_js)
	target_compile_definitions(${v8_js} PRIVATE INCLUDE_ISOLATED_V8)
	target_sources(${v8_js}
		PRIVATE
			evaluation/code_cache.cc
			evaluation/module.cc
			evaluation/script.cc
			isolated/agent.cc
			isolated/clock.cc
			isolated/cluster.cc
			isolated/executor.cc
			isolated/external_references.cc
			isolated/memory_policy.cc
			isolated/platform.cc
			isolated/snapshot.cc
			platform/delegate.cc
			platform/foreground_runner.cc
			platform/thread_cache.cc
		PUBLIC FILE_SET CXX_MODULES FILES
			evaluation/code_cache.h.cc
			evaluation/module.h.cc
			evaluation/origin.cc
			evaluation/script.h.cc
			isolated/agent.h.cc
			isolated/clock.h.cc
			isolated/cluster.h.cc
			isolated/executor.h.cc
			isolated/external_references.h.cc
			isolated/memory_policy.h.cc
			isolated/platform.h.cc
			isolated/snapshot.h.cc
			platform/delegate.h.cc
			platform/foreground_runner.h.cc
			platform/foreground_scheduler.cc
			platform/scheduler.cc
			platform/task_queue.cc
			platform/task_runner.cc
			platform/task.cc
			platform/thread_cache.h.cc
			platform/worker_runner.h.cc
			platform/worker_scheduler.cc
	)
endif()
