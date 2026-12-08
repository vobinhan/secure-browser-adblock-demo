cmake_minimum_required(VERSION 3.24)
project(SecureBrowserQtClient LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
find_package(SecureBrowser 1 CONFIG REQUIRED)
if(NOT SecureBrowser_WITH_BUNDLED_CEF)
    message(FATAL_ERROR "Select the Secure Browser SDK package with bundled CEF.")
endif()

qt_add_executable(secure_browser_qt_client
    ui/main.cpp
    ui/mainwindow.cpp
    ui/mainwindow.h
    ui/mainwindow.ui)
set_target_properties(secure_browser_qt_client PROPERTIES
    AUTOUIC ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
target_compile_features(secure_browser_qt_client PRIVATE cxx_std_17)
target_link_libraries(secure_browser_qt_client PRIVATE Qt6::Widgets SecureBrowser::shared)
target_compile_definitions(secure_browser_qt_client PRIVATE
    SB_CLIENT_SUBPROCESS="$<TARGET_FILE:SecureBrowser::subprocess>"
    SB_CLIENT_RUNTIME_DIR="${SecureBrowser_RUNTIME_DIR}")

configure_file(adblock.rules "${CMAKE_CURRENT_BINARY_DIR}/bin/adblock.rules" COPYONLY)
