cmake_minimum_required(VERSION 3.24)
project(SecureBrowserSDK VERSION 1.0.0 LANGUAGES C CXX)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(Threads REQUIRED)
option(SB_BUILD_BROWSER "Build the CEF browser SDK" ON)
option(SB_BUNDLE_CEF "Install the CEF runtime with the browser SDK" OFF)
if(SB_BUNDLE_CEF AND NOT SB_BUILD_BROWSER)
    message(FATAL_ERROR "SB_BUNDLE_CEF requires SB_BUILD_BROWSER=ON.")
endif()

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
    if(SB_BUNDLE_CEF)
        file(RELATIVE_PATH runtimeFromLibrary "${CMAKE_INSTALL_FULL_LIBDIR}"
            "${CMAKE_INSTALL_FULL_BINDIR}")
        set_target_properties(secure_browser_shared PROPERTIES
            INSTALL_RPATH "$ORIGIN/${runtimeFromLibrary}")

        set(runtimeBinaries ${CEF_BINARY_FILES})
        list(REMOVE_ITEM runtimeBinaries chrome-sandbox)
        list(TRANSFORM runtimeBinaries PREPEND "${CEF_ROOT}/Release/")
        install(FILES ${runtimeBinaries} DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(PROGRAMS "${CEF_ROOT}/Release/chrome-sandbox" DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(DIRECTORY "${CEF_ROOT}/Resources/" DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(FILES "${CEF_ROOT}/LICENSE.txt" "${CEF_ROOT}/CREDITS.html" "${CEF_ROOT}/README.txt"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/SecureBrowser/cef")
        install(FILES CLIENT_GUIDE.md DESTINATION . RENAME README.md)
        install(DIRECTORY examples/bundled_client/
            DESTINATION "${CMAKE_INSTALL_DATADIR}/SecureBrowser/examples/bundled_client")
    else()
        set(SB_EXTERNAL_CEF_ROOT "${CEF_ROOT}")
    endif()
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
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser
    PATH_VARS CMAKE_INSTALL_BINDIR)
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfigVersion.cmake"
    COMPATIBILITY SameMajorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser)
