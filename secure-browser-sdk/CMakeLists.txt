cmake_minimum_required(VERSION 3.24)
project(SecureBrowserSDK VERSION 1.0.0 LANGUAGES C CXX)
include(CTest)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(Threads REQUIRED)

set(SDK_SOURCES
    src/api/sdk_api.cpp
    src/api/adblock_api.cpp
    src/adblock/engine.cpp
    src/adblock/rule_parser.cpp
    src/adblock/rule_matcher.cpp
    src/adblock/url.cpp)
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
set_target_properties(secure_browser_shared PROPERTIES OUTPUT_NAME secure_browser
    EXPORT_NAME shared VERSION ${PROJECT_VERSION} SOVERSION 1)
set_target_properties(secure_browser_static PROPERTIES OUTPUT_NAME secure_browser_static EXPORT_NAME static)
target_compile_definitions(secure_browser_shared PRIVATE SB_SHARED SB_EXPORTS INTERFACE SB_SHARED)
add_library(SecureBrowser::static ALIAS secure_browser_static)
add_library(SecureBrowser::shared ALIAS secure_browser_shared)

install(TARGETS secure_browser_static secure_browser_shared EXPORT SecureBrowserTargets)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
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
endif()
