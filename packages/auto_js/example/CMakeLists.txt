cmake_minimum_required(VERSION 4.5.0 FATAL_ERROR)

# C++26 with `import std`
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
project(example LANGUAGES C CXX)
unset(CMAKE_CXX_SCAN_FOR_MODULES)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# compilation settings
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# napi configuration
include(FindNpmPackage)
set(NAPI_VERSION 10)
find_package_from_npm(@auto_js/napi PROPAGATE auto_js napi_js)

# target
add_library(example SHARED)
set_target_properties(example PROPERTIES PREFIX "" SUFFIX ".node")
target_link_libraries(example PRIVATE ${auto_js} ${napi_js} utility_js)

# sources
target_sources(example
	PRIVATE
		main.cc
)
