cmake_minimum_required(VERSION 3.24)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    project(SecureBrowserApp LANGUAGES C CXX)
endif()

if(NOT TARGET SecureBrowser::static)
    find_package(SecureBrowser 1 CONFIG REQUIRED)
endif()
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
find_package(X11 REQUIRED)
include(cmake/cef.cmake)
add_subdirectory(ui)

target_sources(secure_browser_demo PRIVATE
    cef/browser/browser_session.h
    cef/browser/browser_session.cpp
    cef/client/browser_client.h
    cef/client/browser_client.cpp
    cef/integration/cef_request_adapter.h
    cef/integration/cef_request_adapter.cpp
    cef/runtime/cef_runtime.h
    cef/runtime/cef_runtime.cpp
    cef/sdk/session.h
    cef/sdk/session.cpp
    cef/sdk/adblock/adblock.h
    cef/sdk/adblock/adblock.cpp)
target_include_directories(secure_browser_demo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(secure_browser_demo SYSTEM PRIVATE "${CEF_ROOT}")
target_link_libraries(secure_browser_demo PRIVATE X11::X11
    SecureBrowser::static libcef_dll_wrapper cef_runtime ${CEF_STANDARD_LIBS})
set_target_properties(secure_browser_demo PROPERTIES
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "$ORIGIN")
configure_file(cef/sdk/adblock/adblock.rules "${CMAKE_BINARY_DIR}/bin/adblock.rules" COPYONLY)
