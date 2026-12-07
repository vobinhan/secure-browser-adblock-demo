cmake_minimum_required(VERSION 3.24)
project(SecureBrowserSDK VERSION 1.0.0 LANGUAGES C CXX)
include(CTest)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(Threads REQUIRED)
option(SB_BUILD_BROWSER "Build the CEF browser SDK" ON)
option(SB_RUN_BROWSER_TEST "Run the browser smoke test on a host with CEF sandbox support" OFF)

set(SDK_SOURCES
    src/api/sdk_api.cpp
    src/api/adblock_api.cpp
    src/adblock/engine.cpp
    src/adblock/rule_parser.cpp
    src/adblock/rule_matcher.cpp
    src/adblock/url.cpp)

if(SB_BUILD_BROWSER)
    include(cmake/cef.cmake)
    find_package(X11 REQUIRED)
    list(APPEND SDK_SOURCES
        src/api/browser_api.cpp
        src/browser/runtime.cpp
        src/browser/browser_manager.cpp
        src/browser/cef_adapter.cpp)
endif()

add_library(secure_browser_static STATIC ${SDK_SOURCES})
add_library(secure_browser_shared SHARED ${SDK_SOURCES})
foreach(target secure_browser_static secure_browser_shared)
    target_compile_features(${target} PRIVATE cxx_std_17)
    target_include_directories(${target} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(${target} PRIVATE Threads::Threads)
    set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON POSITION_INDEPENDENT_CODE ON)
endforeach()
if(SB_BUILD_BROWSER)
    foreach(target secure_browser_static secure_browser_shared)
        target_compile_features(${target} PRIVATE cxx_std_20)
        target_compile_definitions(${target} PRIVATE SB_WITH_CEF)
        target_include_directories(${target} SYSTEM PRIVATE "${CEF_ROOT}")
        target_link_libraries(${target} PRIVATE libcef_dll_wrapper SecureBrowser::cef X11::X11 ${CMAKE_DL_LIBS})
    endforeach()
    # The host must load libcef before libc for Chromium's Linux close interposer.
    target_link_libraries(secure_browser_shared INTERFACE
        "-Wl,--push-state,--no-as-needed" SecureBrowser::cef "-Wl,--pop-state")
    add_executable(secure_browser_subprocess examples/cef_subprocess.cpp)
    add_executable(SecureBrowser::subprocess ALIAS secure_browser_subprocess)
    target_compile_features(secure_browser_subprocess PRIVATE cxx_std_20)
    target_include_directories(secure_browser_subprocess SYSTEM PRIVATE "${CEF_ROOT}")
    target_link_libraries(secure_browser_subprocess PRIVATE libcef_dll_wrapper SecureBrowser::cef ${CMAKE_DL_LIBS})
    set_target_properties(secure_browser_shared PROPERTIES INSTALL_RPATH "${CEF_ROOT}/Release")
    set_target_properties(secure_browser_subprocess PROPERTIES
        EXPORT_NAME subprocess BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    install(TARGETS libcef_dll_wrapper EXPORT SecureBrowserTargets)
    install(TARGETS secure_browser_subprocess EXPORT SecureBrowserTargets)
endif()
set_target_properties(secure_browser_shared PROPERTIES OUTPUT_NAME secure_browser
    EXPORT_NAME shared VERSION ${PROJECT_VERSION} SOVERSION 1)
set_target_properties(secure_browser_static PROPERTIES OUTPUT_NAME secure_browser_static EXPORT_NAME static)
target_compile_definitions(secure_browser_shared PRIVATE SB_SHARED SB_EXPORTS INTERFACE SB_SHARED)
add_library(SecureBrowser::static ALIAS secure_browser_static)
add_library(SecureBrowser::shared ALIAS secure_browser_shared)

install(TARGETS secure_browser_static secure_browser_shared EXPORT SecureBrowserTargets)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} PATTERN "browser.h" EXCLUDE)
if(SB_BUILD_BROWSER)
    install(FILES include/secure_browser/browser.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/secure_browser)
endif()
install(EXPORT SecureBrowserTargets NAMESPACE SecureBrowser::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser)
configure_package_config_file(cmake/SecureBrowserConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser)
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfigVersion.cmake"
    COMPATIBILITY SameMajorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser)

if(BUILD_TESTING)
    foreach(kind static shared)
        add_executable(sdk_${kind}_test tests/adblock_test.c)
        target_link_libraries(sdk_${kind}_test PRIVATE SecureBrowser::${kind})
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-${kind}")
        add_test(NAME sdk_${kind} COMMAND sdk_${kind}_test
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-${kind}")
    endforeach()
    add_executable(sdk_concurrency_test tests/concurrency_test.cpp)
    target_compile_features(sdk_concurrency_test PRIVATE cxx_std_17)
    target_link_libraries(sdk_concurrency_test PRIVATE SecureBrowser::static Threads::Threads)
    add_test(NAME sdk_concurrency COMMAND sdk_concurrency_test)
    if(SB_BUILD_BROWSER)
        add_executable(sdk_browser_smoke tests/browser_smoke.c)
        target_link_libraries(sdk_browser_smoke PRIVATE SecureBrowser::shared)
        foreach(asset IN LISTS CEF_BINARY_FILES)
            file(CREATE_LINK "${CEF_ROOT}/Release/${asset}"
                "${CMAKE_CURRENT_BINARY_DIR}/${asset}" SYMBOLIC)
        endforeach()
        foreach(asset IN LISTS CEF_RESOURCE_FILES)
            file(CREATE_LINK "${CEF_ROOT}/Resources/${asset}"
                "${CMAKE_CURRENT_BINARY_DIR}/${asset}" SYMBOLIC)
        endforeach()
        if(SB_RUN_BROWSER_TEST)
            add_test(NAME sdk_browser_smoke COMMAND sdk_browser_smoke
                "$<TARGET_FILE:secure_browser_subprocess>" "${CEF_ROOT}/Resources"
                "${CEF_ROOT}/Resources/locales" "${CMAKE_CURRENT_BINARY_DIR}/test-browser-profile")
            set_tests_properties(sdk_browser_smoke PROPERTIES TIMEOUT 40 LABELS browser)
        endif()
    endif()
endif()
