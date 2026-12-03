cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(SecureBrowserApp LANGUAGES C CXX)
endif()
if(NOT TARGET SecureBrowser::static)
    find_package(SecureBrowser 1 CONFIG REQUIRED)
endif()

include(cmake/cef.cmake)
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
find_package(X11 REQUIRED)

set(CEF_APP_HEADERS
    cef/browser/browser_session.h
    cef/client/browser_client.h
    cef/integration/cef_request_adapter.h
    cef/runtime/cef_runtime.h
    cef/sdk/adblock/adblock.h
    cef/sdk/session.h)
set(CEF_APP_SOURCES
    cef/browser/browser_session.cpp
    cef/client/browser_client.cpp
    cef/integration/cef_request_adapter.cpp
    cef/runtime/cef_runtime.cpp
    cef/sdk/adblock/adblock.cpp
    cef/sdk/session.cpp)

add_executable(secure_browser_demo
    ${CEF_APP_HEADERS}
    ${CEF_APP_SOURCES}
    cef/sdk/adblock/adblock.rules
    cmake/cef.cmake)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Header Files" FILES ${CEF_APP_HEADERS})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Source Files" FILES ${CEF_APP_SOURCES})
source_group("Header Files\\ui" FILES ui/mainwindow.h)
source_group("Source Files\\ui" FILES ui/main.cpp ui/mainwindow.cpp)
source_group("Forms" FILES ui/mainwindow.ui)
source_group("CMake Modules" FILES cmake/cef.cmake)
source_group("Resources" FILES cef/sdk/adblock/adblock.rules)

target_compile_features(secure_browser_demo PRIVATE cxx_std_20)
target_include_directories(secure_browser_demo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(secure_browser_demo SYSTEM PRIVATE "${CEF_ROOT}")
target_link_libraries(secure_browser_demo PRIVATE X11::X11
    SecureBrowser::static libcef_dll_wrapper cef_runtime ${CEF_STANDARD_LIBS})
set_target_properties(secure_browser_demo PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
add_subdirectory(ui)
configure_file(cef/sdk/adblock/adblock.rules "${CMAKE_BINARY_DIR}/bin/adblock.rules" COPYONLY)
