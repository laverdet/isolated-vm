# A library which is both a napi module and an isolated-vm addon
set(EXPORT_IS_EXPORT OFF)
set(AUTO_JS_PREFIX isolated_)
find_package_from_npm(@isolated-vm/experimental PROPAGATE auto_js isolated_vm)
find_package_from_npm(@auto_js/napi AS @auto_js/isolated_napi PROPAGATE napi_js)

add_library(addon_test SHARED)
set_target_properties(addon_test PROPERTIES PREFIX "" SUFFIX ".node")
target_link_libraries(addon_test PRIVATE ${auto_js} ${napi_js} ${isolated_vm} utility_js)
target_sources(addon_test PRIVATE main.cc)
add_dependencies(addon_test backend_napi_v8)
add_test(NAME addon_test COMMAND node "${CMAKE_CURRENT_SOURCE_DIR}/addon_test.js" $<TARGET_FILE:addon_test>)
add_test(NAME addon_test_napi COMMAND node "${CMAKE_CURRENT_SOURCE_DIR}/addon_test.js" napi $<TARGET_FILE:addon_test>)
