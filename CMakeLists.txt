message(STATUS "Cmake version: ${CMAKE_VERSION}")

# Mess of `import std` configuration
cmake_minimum_required(VERSION 4.0.0 FATAL_ERROR)
add_compile_options(
	$<$<CXX_COMPILER_ID:Clang>:-fno-modules-reduced-bmi>
	$<$<CXX_COMPILER_ID:Clang>:-Wno-include-angled-in-module-purview>
	$<$<CXX_COMPILER_ID:Clang>:-Wno-reserved-module-identifier>
)

if(TEST_STDLIB STREQUAL libc++)
	# Build with libc++ if you want
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -stdlib=libc++")
	set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -stdlib=libc++ -lc++abi")
elseif(TEST_STDLIB STREQUAL "stl")
	# Or test compilation against STL
	# ninja -C build-stl backend_napi_v8
	add_compile_options(--target=x86_64-pc-windows -Wno-character-conversion -Wno-language-extension-token -Wno-nested-anon-types -Wno-extra-semi -Wno-ignored-attributes)
	add_compile_definitions(_ITERATOR_DEBUG_LEVEL=0)
	include_directories(/root/windows/include /root/windows/shared /root/windows/ucrt /root/windows/um /root/windows/boost)
	set(CMAKE_CXX_STDLIB_MODULES_JSON "/root/windows/stl.modules.json")
	set(COMPILE_ONLY ON)
elseif(DEFINED TEST_STDLIB)
	message(FATAL_ERROR "Invalid value for TEST_STDLIB: ${TEST_STDLIB}")
endif()

# C++26 environment
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
if (CMAKE_VERSION VERSION_LESS "4.5.0")
	if (CMAKE_VERSION VERSION_GREATER_EQUAL "4.4.0")
		set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
	elseif (CMAKE_VERSION VERSION_GREATER_EQUAL "4.3.0")
		set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
	else()
		set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "d0edc3af-4c50-42ea-a356-e2862fe7a444")
	endif()
endif()

# Project config
project(isolated_vm LANGUAGES C CXX)
message(STATUS "C++ Standard Library: ${CMAKE_CXX_STANDARD_LIBRARY}")
unset(CMAKE_CXX_SCAN_FOR_MODULES)

# import std;
if (CMAKE_VERSION VERSION_LESS "4.5.0")
	set(CMAKE_CXX_MODULE_STD ON)
endif()

# Use lld (for LTO), gc-sections & identical code folding. lld-link [windows] defaults to both, but
# `/DEBUG` turns them off again so they are explicit.
set(CMAKE_LINKER_TYPE LLD)
add_compile_options(-fdata-sections -ffunction-sections)
if(LINUX)
	add_link_options(-Wl,--gc-sections)
elseif(APPLE)
	add_link_options(-Wl,-dead_strip)
elseif(WIN32)
	add_link_options(LINKER:/OPT:REF)
endif()
if(CMAKE_BUILD_TYPE STREQUAL Release)
	if(LINUX)
		# DT_RELR, requires glibc 2.36
		add_link_options(-Wl,-z,pack-relative-relocs)
	endif()
	if(LINUX OR APPLE)
		add_link_options(-Wl,--icf=all)
	elseif(WIN32)
		add_link_options(LINKER:/OPT:ICF)
	endif()
	if(CMAKE_CXX_COMPILER_ID STREQUAL GNU)
		# lld's identical code folding produces incorrect results with gcc's cold partitions.
		add_compile_options(-fno-reorder-blocks-and-partition)
	endif()
endif()

# Global compiler flags
if(NOT COMPILE_ONLY)
	set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

# Disable RTTI (`std::any` requires RTTI on Windows(?))
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)

# Hidden visibility required to avoid clashing with node's symbols (Ada). Also improves build size
# by a lot.
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

# Release flags
if(CMAKE_BUILD_TYPE STREQUAL Release)
	set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
	# LTO broken in gcc
	# https://gcc.gnu.org/bugzilla/show_bug.cgi?id=123970
	if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
	endif()
endif()

# Check libc++ / libstdc++
# https://stackoverflow.com/questions/42593022/cmake-detect-which-library-libc-or-libstdc-is-configured-to-be-used-against
include(CheckCXXSymbolExists)
check_cxx_symbol_exists(__GLIBCXX__ version GLIBCXX)
check_cxx_symbol_exists(_LIBCPP_VERSION version LIBCPP)

# Apple deployment target
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3")

# Microsoft Visual C++. It can't actually compile the templates in `js`, but this would be required
# if it could.
if(MSVC)
	# Lmfao: "After 20+ years, we’re finally able to set the value for “__cplusplus” macro forward in
	# the MSVC compiler."
	# https://developercommunity.visualstudio.com/t/msvc-incorrectly-defines-cplusplus/139261#T-N223868
	# https://learn.microsoft.com/en-us/cpp/build/reference/zc-cplusplus?view=msvc-170
	add_compile_options(/Zc:__cplusplus)
endif()

# Windows flags. You want /MT and not /MD. This must match the v8 configuration.
if(WIN32 AND NOT DEFINED(CMAKE_MSVC_RUNTIME_LIBRARY))
	if(CMAKE_BUILD_TYPE STREQUAL Debug)
		set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDebug)
	else()
		set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
	endif()
endif()

# Windows Clang flags
if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL Clang)
	# error: unknown attribute 'no_unique_address' ignored [-Werror,-Wunknown-attributes]
	# [[no_unique_address]] Predicate predicate;
	add_compile_options(-Wno-unknown-attributes)
endif()

# Clang & GCC diagnostic flags.
if(CMAKE_CXX_COMPILER_ID STREQUAL Clang OR CMAKE_CXX_COMPILER_ID STREQUAL GNU)
	add_compile_options(-fdiagnostics-color -Wall -Wextra)
	if(NOT COMPILE_ONLY)
		add_compile_options(-Wpedantic)

		# Unused parameters in assert(..)
		add_compile_options(-Wno-unused-parameter)
	endif()
endif()

# With direct handles a `v8::Local<T>` holding Smi 0 is a null `T*`, and v8's inline checks are
# invoked on it. Keep the optimizer from assuming `this` was non-null afterwards, as v8 does:
# https://crbug.com/1139129. Not for GCC: https://gcc.gnu.org/bugzilla/show_bug.cgi?id=97913
if(CMAKE_CXX_COMPILER_ID STREQUAL Clang)
	add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-delete-null-pointer-checks>)
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	# Broken diagnostic
	# /workspace/packages/auto_js/v8/visit.cc:261:57: error: ‘visit_and_accept’ may be used uninitialized [-Werror=maybe-uninitialized]
	#   261 | return immediate(subject.As<v8::Object>(), accept);
	#       |        ~~~~~~~~~^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
	add_compile_options(-Wno-maybe-uninitialized)
	# https://gcc.gnu.org/bugzilla/show_bug.cgi?id=56958
	# https://gcc.gnu.org/bugzilla/show_bug.cgi?id=124977
	# /workspace/packages/auto_js/js/transfer/transfer.cc:141:20: warning: structured binding declaration set but not used [-Wunused-but-set-variable=]
	#   141 | const auto [... unique_types ] = util::pack_unique(accept_types..., visit_types...);
	#       |            ^~~~~~~~~~~~~~~~~~~
	add_compile_options(-Wno-unused -Wno-unused-but-set-parameter -Wno-unused-but-set-variable)

	# https://gcc.gnu.org/bugzilla/show_bug.cgi?id=127576
	add_compile_options(-Wno-strict-aliasing)

	# /workspace/packages/utility/functional/invoke_regular.cc:55:77: note: parameter passing for argument of type ‘util::regular_value<double>’ when C++17 is enabled changed to match C++14 in GCC 10.1
	add_compile_options(-Wno-psabi)

	# https://gcc.gnu.org/bugzilla/show_bug.cgi?id=129883
	add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-module-lazy>)
endif()

# Sanitizer features
if(LINUX AND CMAKE_BUILD_TYPE STREQUAL Debug)
	# Enable (A|L|UB)SAN
	add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fsanitize=address,undefined>)
	# null: every member call on a `v8::Local<T>` holding Smi 0 is a call on a null `this`
	add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-sanitize=null>)
	if(CMAKE_CXX_COMPILER_ID STREQUAL GNU)
		# nonnull-attribute,returns-nonnull-attribute:
		# https://gcc.gnu.org/bugzilla/show_bug.cgi?id=71962
		# vptr: false positive on v8 platform delegate
		add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-sanitize=nonnull-attribute,returns-nonnull-attribute,vptr>)
		add_link_options(-fsanitize=address,undefined)
	else()
		add_link_options(-fsanitize=address,undefined -shared-libasan)
	endif()
endif()

# `find_package_from_npm`, `triplet_util`, & `target_embed_content` from `@auto_js/js`
include(EmbedContent)
include(FindNpmPackage)
include(TripletUtil)

# Mark exported symbols as exported
set(EXPORT_IS_EXPORT ON)

# nodejs require-able module
add_subdirectory(packages/isolated-vm/addon)
add_subdirectory(packages/backend_napi_v8)

# Addon test: `ninja -C build addon_test && ctest --test-dir build`
enable_testing()
add_subdirectory(packages/isolated-vm/addon_test EXCLUDE_FROM_ALL)

# Playground
add_subdirectory(playground EXCLUDE_FROM_ALL)
