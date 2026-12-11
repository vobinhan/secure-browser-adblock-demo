# Yêu cầu CMake 3.24 trở lên cho project Qt độc lập.
cmake_minimum_required(VERSION 3.24)

# Bật compiler C++ cho executable Qt client.
project(SecureBrowserQtClient LANGUAGES CXX)

# Tìm Qt 6.2 trở lên và lấy target Qt6::Widgets.
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)

# Tìm gói có callback cập nhật URL và C API thống kê AdBlock.
find_package(SecureBrowser 2.3 CONFIG REQUIRED
    HINTS "${CMAKE_CURRENT_SOURCE_DIR}/../stage/secure-browser-sdk-browser-linux-x86_64")
if(NOT SecureBrowser_WITH_BUNDLED_CEF)
    # Client đọc đường dẫn helper và tài nguyên từ package bundled.
    message(FATAL_ERROR "Select the Secure Browser SDK package with bundled CEF.")
endif()

# Đặt file rule cục bộ cạnh executable cho lần chạy mặc định.
configure_file(rules/easylist.rules "${CMAKE_CURRENT_BINARY_DIR}/bin/adblock.rules" COPYONLY)

# Tạo executable Qt từ điểm vào, lớp cửa sổ và form do Qt Designer tạo.
qt_add_executable(secure_browser_qt_client
    ui/adblock_switch.cpp
    ui/adblock_switch.h
    ui/main.cpp
    ui/mainwindow.cpp
    ui/mainwindow.h
    ui/mainwindow.ui)

# Sinh ui_mainwindow.h từ form và đặt executable vào bin của thư mục build.
set_target_properties(secure_browser_qt_client PROPERTIES
    AUTOUIC ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

# Cho header do Qt Designer sinh tìm được widget AdBlockSwitch.
target_include_directories(secure_browser_qt_client PRIVATE ui)

# Yêu cầu C++17 trở lên khi biên dịch client.
target_compile_features(secure_browser_qt_client PRIVATE cxx_std_17)

# Liên kết Qt Widgets và shared library SDK đã cài.
target_link_libraries(secure_browser_qt_client PRIVATE Qt6::Widgets SecureBrowser::shared)

# Truyền đường dẫn helper và thư mục runtime cho sb_runtime_config_t trong main.cpp.
target_compile_definitions(secure_browser_qt_client PRIVATE
    SB_CLIENT_SUBPROCESS="$<TARGET_FILE:SecureBrowser::subprocess>"
    SB_CLIENT_RUNTIME_DIR="${SecureBrowser_RUNTIME_DIR}")
