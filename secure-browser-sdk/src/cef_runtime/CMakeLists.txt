sb_add_cef_module(secure_browser_cef_runtime runtime.cpp)
target_link_libraries(secure_browser_cef_runtime_objects PRIVATE Threads::Threads)
target_link_libraries(secure_browser_cef_runtime PRIVATE Threads::Threads)

# CEF chạy helper ở tiến trình con bằng một executable riêng.
add_executable(secure_browser_subprocess cef_subprocess.cpp)
add_executable(SecureBrowser::subprocess ALIAS secure_browser_subprocess)
target_compile_features(secure_browser_subprocess PRIVATE cxx_std_20)
target_include_directories(secure_browser_subprocess SYSTEM PRIVATE "${CEF_ROOT}")
target_link_libraries(secure_browser_subprocess PRIVATE
    libcef_dll_wrapper SecureBrowser::cef ${CMAKE_DL_LIBS})
set_target_properties(secure_browser_subprocess PROPERTIES
    EXPORT_NAME subprocess
    RUNTIME_OUTPUT_DIRECTORY "${SecureBrowserSDK_BINARY_DIR}"
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "$ORIGIN")
