# Yêu cầu CMake 3.24 trở lên cho project Qt độc lập.
cmake_minimum_required(VERSION 3.24)

# Bật compiler C++ cho executable Qt client.
project(SecureBrowserQtClient LANGUAGES CXX)

# Tìm Qt 6.2 trở lên và lấy target Qt6::Widgets.
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)

# Tìm SDK 1.1 qua package config và bổ sung gợi ý từ thư mục stage của repo.
find_package(SecureBrowser 1.1 CONFIG REQUIRED
    HINTS "${CMAKE_CURRENT_SOURCE_DIR}/../stage/secure-browser-sdk-browser-1.1.0-linux-x86_64")
if(NOT SecureBrowser_WITH_BUNDLED_CEF)
    # Client đọc đường dẫn helper và tài nguyên từ package bundled.
    message(FATAL_ERROR "Select the Secure Browser SDK package with bundled CEF.")
endif()

# Tạo executable Qt từ điểm vào, lớp cửa sổ và form do Qt Designer tạo.
qt_add_executable(secure_browser_qt_client
    ui/main.cpp
    ui/mainwindow.cpp
    ui/mainwindow.h
    ui/mainwindow.ui)

# Sinh ui_mainwindow.h từ form và đặt executable vào bin của thư mục build.
set_target_properties(secure_browser_qt_client PROPERTIES
    AUTOUIC ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

# Yêu cầu C++17 trở lên khi biên dịch client.
target_compile_features(secure_browser_qt_client PRIVATE cxx_std_17)

# Liên kết Qt Widgets và shared library SDK đã cài.
target_link_libraries(secure_browser_qt_client PRIVATE Qt6::Widgets SecureBrowser::shared)

# Truyền đường dẫn helper và thư mục runtime cho sb_runtime_config_t trong main.cpp.
target_compile_definitions(secure_browser_qt_client PRIVATE
    SB_CLIENT_SUBPROCESS="$<TARGET_FILE:SecureBrowser::subprocess>"
    SB_CLIENT_RUNTIME_DIR="${SecureBrowser_RUNTIME_DIR}")

# Cho phép truyền file EasyList đã tải qua biến cache SB_EASYLIST_SOURCE.
set(SB_EASYLIST_SOURCE "" CACHE FILEPATH "Local EasyList file to import instead of downloading it")

# Xác định lần lượt file đầu ra, script chuyển đổi và bộ rule cục bộ.
set(easyListRules "${CMAKE_CURRENT_BINARY_DIR}/bin/easylist.rules")
set(easyListScript "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ImportEasyList.cmake")
set(defaultRules "${CMAKE_CURRENT_SOURCE_DIR}/default-adblock.rules")

# Chuẩn bị lệnh cmake và đối số dùng chung cho hai cách chạy script.
set(easyListCommand "${CMAKE_COMMAND}" "-DEASYLIST_INPUT=${SB_EASYLIST_SOURCE}"
    "-DEASYLIST_OUTPUT=${easyListRules}" "-DEASYLIST_BASE_RULES=${defaultRules}")

# Sinh file rule khi thiếu hoặc khi đầu vào thay đổi. Cho phép dùng rule cục bộ khi import lỗi.
# DEPENDS khai báo các đầu vào, VERBATIM giữ cách truyền đối số khi chạy qua Ninja.
add_custom_command(OUTPUT "${easyListRules}"
    COMMAND ${easyListCommand} "-DEASYLIST_ALLOW_FALLBACK=ON" -P "${easyListScript}"
    DEPENDS "${easyListScript}" "${defaultRules}" ${SB_EASYLIST_SOURCE}
    VERBATIM)

# Dùng target trung gian để mỗi lần build client đều kiểm tra file rule.
add_custom_target(easylist_rules DEPENDS "${easyListRules}")
add_dependencies(secure_browser_qt_client easylist_rules)

# Chạy lại bước import khi người dùng gọi target cập nhật và báo lỗi nếu import thất bại.
add_custom_target(update_easylist
    COMMAND ${easyListCommand} -P "${easyListScript}"
    VERBATIM)
