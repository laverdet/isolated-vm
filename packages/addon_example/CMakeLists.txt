# TODO: Clean this up. This is used to test auto_js napi/v8 integrations as well. No one would
# practically want all this in the same project.

# import std;
if (CMAKE_VERSION VERSION_LESS "4.5.0")
	if (CMAKE_VERSION VERSION_GREATER_EQUAL "4.4.0")
		set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
	elseif (CMAKE_VERSION VERSION_GREATER_EQUAL "4.3.0")
		set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
	else()
		set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "d0edc3af-4c50-42ea-a356-e2862fe7a444")
	endif()
endif()
add_compile_options(
	$<$<CXX_COMPILER_ID:Clang>:-Wno-include-angled-in-module-purview>
	$<$<CXX_COMPILER_ID:Clang>:-Wno-reserved-module-identifier>
)

# project settings
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 26)
cmake_minimum_required(VERSION 3.30.0 FATAL_ERROR)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
project(addon_example LANGUAGES C CXX)
unset(CMAKE_CXX_SCAN_FOR_MODULES)

# language settings
if (CMAKE_VERSION VERSION_LESS "4.5.0")
	set(CMAKE_CXX_MODULE_STD ON)
endif()

# compilation settings
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_SKIP_BUILD_RPATH true)
if(APPLE)
	set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3")
	set(CMAKE_SHARED_LINKER_FLAGS "-dynamiclib -undefined dynamic_lookup")
elseif(LINUX)
	set(CMAKE_LINKER_TYPE LLD)
endif()

# nodejs configuration
include(FindNpmPackage)
set(NAPI_VERSION 10)

# `@auto_js/v8` addon, against nodejs headers
set(EXPORT_IS_EXPORT ON)
find_package_from_npm(@auto_js/napi PROPAGATE auto_js napi_js)
find_package_from_npm(@auto_js/v8 PROPAGATE v8_js)
add_library(addon_v8 SHARED)
set_target_properties(addon_v8 PROPERTIES PREFIX "" SUFFIX ".node")
target_compile_definitions(addon_v8 PRIVATE EXPORT_IS_EXPORT NODE_GYP_MODULE_NAME=addon_v8)
target_link_libraries(addon_v8 PRIVATE ${auto_js} ${v8_js} nodejs utility_js)
target_sources(addon_v8
	PRIVATE
		main_v8.cc
)

# napi module & `@isolated-vm/experimental` module in the same library
set(AUTO_JS_PREFIX isolated_)
set(EXPORT_IS_EXPORT OFF)
find_package_from_npm(@auto_js/napi AS @auto_js/isolated_napi PROPAGATE napi_js)
find_package_from_npm(@isolated-vm/experimental PROPAGATE auto_js)
add_library(addon_example SHARED)
set_target_properties(addon_example PROPERTIES PREFIX "" SUFFIX ".node")
target_link_libraries(addon_example PRIVATE ${auto_js} ${napi_js} isolated_vm utility_js)
target_sources(addon_example
	PRIVATE
		main.cc
)
