# Example module for nodejs [`require`], `@isolated-vm/experimental` [`NativeModule`] and the legacy
# `isolated-vm` package [`ivm.NativeModule`], from one library
cmake_minimum_required(VERSION 4.5.0 FATAL_ERROR)

# C++26 with `import std`
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
project(addon_example LANGUAGES C CXX)
unset(CMAKE_CXX_SCAN_FOR_MODULES)

# Compilation settings
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_SKIP_BUILD_RPATH true)
add_compile_options(
	$<$<CXX_COMPILER_ID:Clang>:-Wno-include-angled-in-module-purview>
	$<$<CXX_COMPILER_ID:Clang>:-Wno-reserved-module-identifier>
)

# `@auto_js/napi`, `@auto_js/v8` [against nodejs's v8], & `@isolated-vm/experimental`
include(FindNpmPackage)
set(NAPI_VERSION 10)
find_package_from_npm(@auto_js/napi PROPAGATE auto_js napi_js)
find_package_from_npm(@auto_js/v8 PROPAGATE v8_js)
find_package_from_npm(@isolated-vm/experimental PROPAGATE isolated_vm)
add_library(addon_example SHARED)
set_target_properties(addon_example PROPERTIES PREFIX "")
target_link_libraries(addon_example PRIVATE ${auto_js} ${napi_js} ${v8_js} ${isolated_vm} utility_js)
target_sources(addon_example
	PRIVATE
		main.cc
)
