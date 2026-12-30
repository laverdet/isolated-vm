# Configure and locate dependencies
set(NAPI_VERSION EXPERIMENTAL)
set(AUTO_JS_PREFIX isolated_)
find_package_from_npm(@auto_js/napi AS @auto_js/${AUTO_JS_PREFIX}napi PROPAGATE auto_js napi_js)
find_package_from_npm(@auto_js/v8 AS @auto_js/${AUTO_JS_PREFIX}v8 PROPAGATE v8_js)

# Create a build target: 'backend_napi_v8.triplet' which compiles, but does not "install". This is
# so that the binary in `./build/` matches the distributed binary's filename.
triplet_util(HOST_PLATFORM %p)
set(backend_napi_v8 "backend_napi_v8.${HOST_PLATFORM}")
if(COMPILE_ONLY)
	add_library(${backend_napi_v8} OBJECT)
else()
	add_library(${backend_napi_v8} SHARED)
endif()
target_compile_definitions(${backend_napi_v8} PRIVATE EXPORT_IS_EXPORT)

# Export for `addon_test`
set_property(GLOBAL PROPERTY ISOLATED_VM_BACKEND ${backend_napi_v8})

# An additional target 'backend_napi_v8' which copies or links the binary where nodejs can find it.
add_custom_target(backend_napi_v8)
add_dependencies(backend_napi_v8 ${backend_napi_v8})

# Backend sources
target_sources(${backend_napi_v8}
	PRIVATE
		agent.cc
		capability.cc
		environment.cc
		main.cc
		module/agent.cc
		module/host.cc
		native_module.cc
		realm.cc
		reference/agent.cc
		reference/host.cc
		reference/reference.cc
		runtime/compression.cc
		runtime/encoding.cc
		runtime/runtime.cc
		runtime/url.cc
		runtime/zone.cc
		script/agent.cc
		script/host.cc
		snapshot.cc
		utility.cc
	PUBLIC FILE_SET CXX_MODULES FILES
		_module.cc
		agent_handle.h.cc
		agent.h.cc
		capability.h.cc
		code_cache.h.cc
		environment.h.cc
		lock.cc
		module/agent.h.cc
		module/host.h.cc
		native_module.h.cc
		realm.h.cc
		reference/agent.h.cc
		reference/host.h.cc
		reference/reference.h.cc
		runtime/compression.h.cc
		runtime/encoding.h.cc
		runtime/runtime.h.cc
		runtime/url.h.cc
		runtime/zone.h.cc
		script/agent.h.cc
		script/host.h.cc
		script/script.h.cc
		snapshot.h.cc
		transfer.h.cc
		utility.h.cc
)

# Addon 'isolated_vm' module is built with additional sources. This target is initialized in
# `packages/isolated-vm/addon`
target_sources(isolated_vm
	PRIVATE
		api/value/array_buffer.cc
		api/value/array.cc
		api/value/function.cc
		api/value/object.cc
		api/value/primitive.cc
		api/value/prototype.cc
		api/value/record.cc
		api/value/vector.cc
	PUBLIC FILE_SET CXX_MODULES BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/api" FILES
		api/support/callback_info.cc
		api/support/callback.cc
		api/support/cast.cc
		api/support/initialize.cc
		api/support/lock.cc
)
target_link_libraries(isolated_vm PRIVATE ${v8_js})

# Prevent export of libstdc++ symbols, and "y8" symbols.
if(LINUX)
	set(LOCAL_BACKEND_EXPORTS "${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
	target_link_options(${backend_napi_v8} PRIVATE "-Wl,--version-script=${LOCAL_BACKEND_EXPORTS}")
	set_property(TARGET ${backend_napi_v8} APPEND PROPERTY LINK_DEPENDS "${LOCAL_BACKEND_EXPORTS}")
endif()

# ICU
target_compile_definitions(${backend_napi_v8} PRIVATE U_STATIC_IMPLEMENTATION)
if(LINUX)
	target_link_libraries(${backend_napi_v8} PRIVATE ${CMAKE_DL_LIBS})
endif()

# zlib, from the nodejs headers
target_compile_definitions(${backend_napi_v8} PRIVATE ZLIB_CONST)
if(NOT WIN32)
	target_compile_definitions(${backend_napi_v8} PRIVATE "ZEXPORT=__attribute__((weak))")
endif()

# Ada URL parser
include(DownloadCache)
include(FetchContent)
download_cached(ADA_ARCHIVE "https://github.com/ada-url/ada/releases/download/v4.1.1/singleheader.zip")
FetchContent_Declare(ada
	URL "${ADA_ARCHIVE}"
	URL_HASH SHA256=d87de673260243306f2a20d3a761de7cca8119b9491ac6b4ccdb3c88d731ef5c)
FetchContent_MakeAvailable(ada)
file(WRITE "${ada_SOURCE_DIR}/.clang-tidy" "Checks: '-*'")
add_library(ada STATIC "${ada_SOURCE_DIR}/ada.cpp")
set_target_properties(ada PROPERTIES CXX_SCAN_FOR_MODULES OFF)
target_compile_definitions(ada PUBLIC ADA_INCLUDE_URL_PATTERN=0)
target_compile_options(ada PRIVATE -w)
target_include_directories(ada SYSTEM PUBLIC "${ada_SOURCE_DIR}")

# Link backend target
target_link_libraries(${backend_napi_v8} PRIVATE ${auto_js} ${napi_js} ${v8_js} ada isolated_vm utility_js)

# Emit `xx.node` instead of `libxx.so`
set_target_properties(${backend_napi_v8} PROPERTIES PREFIX "" SUFFIX ".node")

if(APPLE)
	include(MachOMakeWeak)
	mach_o_make_weak(${backend_napi_v8} SYMBOLS
		__ZN2v810Int16Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v810Int32Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v810Uint8Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v811ArrayBuffer15GetBackingStoreEv
		__ZN2v811ArrayBuffer15NewBackingStoreEPvmPFvS1_mS1_ES1_
		__ZN2v811ArrayBuffer3NewEPNS_7IsolateENSt3__110shared_ptrINS_12BackingStoreEEE
		__ZN2v811Uint16Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v811Uint32Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v812BackingStoreD1Ev
		__ZN2v812Float16Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v812Float32Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v812Float64Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v813BigInt64Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v814BigUint64Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v817SharedArrayBuffer15GetBackingStoreEv
		__ZN2v817SharedArrayBuffer15NewBackingStoreEPvmPFvS1_mS1_ES1_
		__ZN2v817SharedArrayBuffer3NewEPNS_7IsolateENSt3__110shared_ptrINS_12BackingStoreEEE
		__ZN2v817Uint8ClampedArray3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v86Object3GetENS_5LocalINS_7ContextEEEj
		__ZN2v86Object3HasENS_5LocalINS_7ContextEEEj
		__ZN2v87Isolate10GetCurrentEv
		__ZN2v87Isolate17GetCurrentContextEv
		__ZN2v88DataView3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZN2v88TryCatch5ResetEv
		__ZN2v88TryCatchC1EPNS_7IsolateE
		__ZN2v88TryCatchD1Ev
		__ZN2v89Int8Array3NewENS_5LocalINS_17SharedArrayBufferEEEmm
		__ZNK2v812BackingStore4DataEv
		__ZNK2v817SharedArrayBuffer10ByteLengthEv
		__ZNK2v85Value10FullIsTrueEv
		__ZNK2v85Value10IsFunctionEv
		__ZNK2v85Value11FullIsFalseEv
		__ZNK2v85Value7IsArrayEv
		__ZNK2v85Value7IsInt32Ev
		__ZNK2v85Value8IsBigIntEv
		__ZNK2v85Value8IsNumberEv
		__ZNK2v85Value8IsObjectEv
		__ZNK2v86String9IsOneByteEv
		__ZNK2v88TryCatch9ExceptionEv
		__ZNK2v88TryCatch9HasCaughtEv
		_deflate
		_deflateEnd
		_deflateInit2_
		_inflate
		_inflateEnd
		_inflateInit2_
		_uv_dlclose
		_uv_dlerror
		_uv_dlopen
		_uv_dlsym
	)
endif()

# Windows linking
if(WIN32)
	string(TOLOWER ${CMAKE_HOST_SYSTEM_PROCESSOR} NODE_ARCH)
	if(NODE_ARCH STREQUAL amd64)
		set(NODE_ARCH x64)
	endif()
	target_link_directories(${backend_napi_v8} PUBLIC ${NODE_DIST_DIR}/win-${NODE_ARCH})
	# Windows `.pdb` file for debug symbols. CMake's link rule appends its own `/pdb:` after these
	# flags, so the PDB takes the default name.
	set(LOCAL_BACKEND_PDB "${CMAKE_CURRENT_BINARY_DIR}/backend_napi_v8.${HOST_PLATFORM}.pdb")
	target_link_options(${backend_napi_v8} PRIVATE LINKER:/DEBUG)
endif()

# Install
if(NOT DEFINED IVM_INSTALL)
	set(IVM_INSTALL link)
endif()
if(IVM_INSTALL STREQUAL artifacts)
	# Copy to `artifacts`; `auto_js prepublish` will generate the real `package.json` at release time.
	# We still need the placeholder `package.json` for testing.
	set(LOCAL_BACKEND_PACKAGE "${CMAKE_CURRENT_BINARY_DIR}/artifacts/${HOST_PLATFORM}")
	set(LOCAL_BACKEND_BINARY "${CMAKE_CURRENT_BINARY_DIR}/backend_napi_v8.${HOST_PLATFORM}.node")
	if(APPLE)
		# macOS `.dSYM` bundle for debug symbols
		find_program(DSYMUTIL dsymutil REQUIRED)
		add_custom_command(
			TARGET backend_napi_v8 POST_BUILD
			COMMAND ${DSYMUTIL} "${LOCAL_BACKEND_BINARY}" -o "${LOCAL_BACKEND_PACKAGE}/backend_napi_v8.${HOST_PLATFORM}.node.dSYM"
			COMMAND ${CMAKE_STRIP} -x -o "${LOCAL_BACKEND_PACKAGE}/backend_napi_v8.${HOST_PLATFORM}.node" "${LOCAL_BACKEND_BINARY}")
	elseif(LINUX)
		# Linux `.debug` file for debug symbols
		set(LOCAL_BACKEND_DEBUG "${LOCAL_BACKEND_PACKAGE}/backend_napi_v8.${HOST_PLATFORM}.node.debug")
		add_custom_command(
			TARGET backend_napi_v8 POST_BUILD
			COMMAND ${CMAKE_OBJCOPY} --only-keep-debug "${LOCAL_BACKEND_BINARY}" "${LOCAL_BACKEND_DEBUG}"
			COMMAND ${CMAKE_OBJCOPY} --strip-all "--add-gnu-debuglink=${LOCAL_BACKEND_DEBUG}" "${LOCAL_BACKEND_BINARY}" "${LOCAL_BACKEND_PACKAGE}/backend_napi_v8.${HOST_PLATFORM}.node")
	elseif(WIN32)
		add_custom_command(
			TARGET backend_napi_v8 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy
			"${LOCAL_BACKEND_BINARY}"
			"${CMAKE_CURRENT_BINARY_DIR}/backend_napi_v8.${HOST_PLATFORM}.lib"
			"${LOCAL_BACKEND_PDB}"
			"${LOCAL_BACKEND_PACKAGE}/")
	else()
		message(FATAL_ERROR "Unsupported platform")
	endif()
elseif(IVM_INSTALL STREQUAL link)
	# Setup development package
	set(LOCAL_BACKEND_PACKAGE "${CMAKE_CURRENT_BINARY_DIR}")
	set(LOCAL_NODE_MODULES "${CMAKE_SOURCE_DIR}/packages/isolated-vm/node_modules/@isolated-vm")
	cmake_path(RELATIVE_PATH CMAKE_CURRENT_BINARY_DIR BASE_DIRECTORY "${LOCAL_NODE_MODULES}" OUTPUT_VARIABLE LOCAL_BACKEND_RELATIVE)
	add_custom_command(
		TARGET backend_napi_v8 POST_BUILD COMMAND ${CMAKE_COMMAND} -E create_symlink
		"${LOCAL_BACKEND_RELATIVE}"
		"${LOCAL_NODE_MODULES}/experimental-${HOST_PLATFORM}")
endif()
file(WRITE "${LOCAL_BACKEND_PACKAGE}/package.json" "{\"main\":\"backend_napi_v8.${HOST_PLATFORM}.node\"}\n")

# Full ICU data sidecar
add_custom_command(
	TARGET backend_napi_v8 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
	"${V8_LIBRARY_PATH}/icudtl.dat"
	"${LOCAL_BACKEND_PACKAGE}/icudtl.dat")
