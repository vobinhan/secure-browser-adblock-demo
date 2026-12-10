function(sb_add_sdk_core_objects target)
    sb_add_objects(${target} ../api/sdk_api.cpp)
    target_compile_features(${target} PRIVATE cxx_std_17)
    target_compile_definitions(${target} PRIVATE SB_SDK_VERSION="${PROJECT_VERSION}")

    if(SB_BUILD_BROWSER)
        target_sources(${target} PRIVATE ../api/browser_api.cpp ../api/browser_adblock_api.cpp)
        target_compile_features(${target} PRIVATE cxx_std_20)
        target_compile_definitions(${target} PRIVATE SB_WITH_CEF)
        target_include_directories(${target} SYSTEM PRIVATE "${CEF_ROOT}")
    endif()
endfunction()

# Public C API dùng macro export riêng khi build shared SDK.
sb_add_sdk_core_objects(secure_browser_sdk_core_objects)
sb_add_sdk_core_objects(secure_browser_sdk_core_shared_objects)
target_compile_definitions(secure_browser_sdk_core_shared_objects PRIVATE SB_SHARED SB_EXPORTS)

add_library(secure_browser_sdk_core STATIC EXCLUDE_FROM_ALL
    $<TARGET_OBJECTS:secure_browser_sdk_core_objects>)
if(SB_BUILD_BROWSER)
    target_link_libraries(secure_browser_sdk_core PRIVATE
        secure_browser_cef_runtime secure_browser_browser_manager)
endif()
