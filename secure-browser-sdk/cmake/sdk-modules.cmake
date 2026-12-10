# Biên dịch object để SDK tĩnh và động có thể gom mã của từng module.
function(sb_add_objects target)
    add_library(${target} OBJECT ${ARGN})
    target_include_directories(${target} PRIVATE
        "${SecureBrowserSDK_SOURCE_DIR}/include"
        "${SecureBrowserSDK_SOURCE_DIR}/src")
    set_target_properties(${target} PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        POSITION_INDEPENDENT_CODE ON)
endfunction()

function(sb_add_cef_module target)
    sb_add_objects(${target}_objects ${ARGN})
    target_compile_features(${target}_objects PRIVATE cxx_std_20)
    target_include_directories(${target}_objects SYSTEM PRIVATE "${CEF_ROOT}")

    # Archive module dành cho build riêng. SDK lấy object trực tiếp.
    add_library(${target} STATIC EXCLUDE_FROM_ALL $<TARGET_OBJECTS:${target}_objects>)
    target_link_libraries(${target} PRIVATE libcef_dll_wrapper SecureBrowser::cef ${CMAKE_DL_LIBS})
endfunction()
