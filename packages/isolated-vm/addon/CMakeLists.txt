# Share `auto_js` targets with an addon's libraries
if(EXPORT_IS_EXPORT)
	# Share `auto_js` targets with an addon's libraries
	set(AUTO_JS_PREFIX isolated_)
	set(isolated_vm isolated_vm)
else()
	# Only the case for addon_test
	set(isolated_vm isolated_vm_import)
endif()
find_package_from_npm(@auto_js/js AS @auto_js/${AUTO_JS_PREFIX}js PROPAGATE auto_js)

add_library(${isolated_vm} OBJECT)
set_npm_package_properties(@isolated-vm/experimental auto_js isolated_vm)
target_link_libraries(${isolated_vm} PRIVATE ${auto_js} utility_js)
target_sources(${isolated_vm}
	PUBLIC FILE_SET CXX_MODULES FILES
		_module.cc
		handle/local_of.cc
		handle/types.cc
		handle/value_of.cc
		support/callback_info.cc
		support/callback_storage.cc
		support/free_function.cc
		support/initialize.cc
		support/lock.cc
		transfer/accept.cc
		transfer/visit.cc
		value/array_buffer.cc
		value/array.cc
		value/function.cc
		value/function.h.cc
		value/object.cc
		value/primitive.cc
		value/prototype.cc
		value/record.cc
		value/value.cc
		value/vector.cc
)

if(EXPORT_IS_EXPORT)
	# Activate 'EXPORT' macro
	target_compile_definitions(${isolated_vm} PRIVATE EXPORT_IS_EXPORT)
	target_link_options(${isolated_vm} INTERFACE $<$<PLATFORM_ID:Linux>:-Wl,-Bsymbolic>)
else()
	# Backend is a weak dependency
	if(LINUX)
		target_link_options(${isolated_vm} INTERFACE
			-Wl,-z,lazy
			"-Wl,--dynamic-list=${CMAKE_CURRENT_SOURCE_DIR}/dynamic_list.txt")
	else()
		# Probably the resolved solib from npm, or the direct target for addon_test
		get_property(ISOLATED_VM_BACKEND_TARGET GLOBAL PROPERTY ISOLATED_VM_BACKEND)
		if(ISOLATED_VM_BACKEND_TARGET)
			# Linked by path rather than as a target, which would also bring in the backend's own copy of
			# this module
			set(ISOLATED_VM_BACKEND_NAME "$<TARGET_FILE_NAME:${ISOLATED_VM_BACKEND_TARGET}>")
			if(APPLE)
				set(ISOLATED_VM_BACKEND "$<TARGET_FILE:${ISOLATED_VM_BACKEND_TARGET}>")
			else()
				set(ISOLATED_VM_BACKEND "$<TARGET_LINKER_FILE:${ISOLATED_VM_BACKEND_TARGET}>")
			endif()
			add_dependencies(${isolated_vm} ${ISOLATED_VM_BACKEND_TARGET})
		else()
			execute_process(COMMAND node "${CMAKE_CURRENT_SOURCE_DIR}/resolve.js" OUTPUT_STRIP_TRAILING_WHITESPACE OUTPUT_VARIABLE ISOLATED_VM_PATH RESULT_VARIABLE RESULT)
			if(NOT RESULT STREQUAL 0)
				message(FATAL_ERROR "Failed to find isolated-vm")
			endif()
			message(STATUS "Linking isolated-vm from '${ISOLATED_VM_PATH}'")
			cmake_path(GET ISOLATED_VM_PATH FILENAME ISOLATED_VM_BACKEND_NAME)
			if(APPLE)
				set(ISOLATED_VM_BACKEND "${ISOLATED_VM_PATH}")
			else()
				# Windows needs this sidecar lib information
				cmake_path(REPLACE_EXTENSION ISOLATED_VM_PATH LAST_ONLY ".lib" OUTPUT_VARIABLE ISOLATED_VM_BACKEND)
			endif()
		endif()
		if(APPLE)
			# On macOS [ld64] we link directly to the dylib path
			target_link_libraries(${isolated_vm} PRIVATE "$<LINK_LIBRARY:WEAK_LIBRARY,${ISOLATED_VM_BACKEND}>")
		elseif(WIN32)
			# The backend is delay loaded
			target_link_libraries(${isolated_vm} PRIVATE ${ISOLATED_VM_BACKEND} delayimp.lib)
			target_link_options(${isolated_vm} INTERFACE "-Wl,/DELAYLOAD:${ISOLATED_VM_BACKEND_NAME}")
		endif()
	endif()
endif()
