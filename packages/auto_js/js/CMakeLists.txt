# Locate dependency
find_package_from_npm(@auto_js/utility)

# Initialize target [auto_js or auto_isolated_js]
set(auto_js auto_${AUTO_JS_PREFIX}js)
add_library(${auto_js} STATIC)
set_npm_package_properties(@auto_js/js auto_js)
target_compile_features(${auto_js} PUBLIC cxx_std_23)
target_link_libraries(${auto_js} PRIVATE utility_js)

# Activate 'EXPORT' macro (for js::error typeinfo)
if(EXPORT_IS_EXPORT)
	target_compile_definitions(${auto_js} PRIVATE EXPORT_IS_EXPORT)
endif()

# Sources
target_sources(${auto_js}
	PUBLIC FILE_SET CXX_MODULES FILES
		_module.cc
		enum/accept.cc
		enum/types.cc
		enum/visit.cc
		external/accept.cc
		intrinsics/accept.cc
		intrinsics/array_buffer.cc
		intrinsics/bigint.cc
		intrinsics/date.cc
		intrinsics/error.cc
		intrinsics/external.cc
		intrinsics/visit.cc
		primitive/accept.cc
		primitive/types.cc
		primitive/visit.cc
		reference/accept.cc
		reference/reference_of.cc
		reference/referential_value.cc
		reference/visit.cc
		struct/accept.cc
		struct/types.cc
		struct/visit.cc
		support/functional.cc
		tag.cc
		transfer/accept.cc
		transfer/deferred_receiver.cc
		transfer/transfer.cc
		transfer/types.cc
		transfer/visit.cc
		tuple/accept.cc
		tuple/types.cc
		tuple/visit.cc
		type/function.cc
		type/property.cc
		union/accept.cc
		union/types.cc
		union/visit.cc
		value.cc
		variant/accept.cc
		variant/types.cc
		variant/visit.cc
		vector/accept.cc
		vector/vector_of.cc
		vector/visit.cc
)

# consteval assertions for troubleshooting
if(CMAKE_BUILD_TYPE STREQUAL Debug)
	target_sources(${auto_js}
		PRIVATE
			assertions.cc
	)
endif()
