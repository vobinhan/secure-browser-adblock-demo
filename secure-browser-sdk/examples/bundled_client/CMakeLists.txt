# Yêu cầu phiên bản CMake dùng để configure ví dụ độc lập.
cmake_minimum_required(VERSION 3.24)

# Bật C cho main.c và C++ cho các kiểm tra toolchain của package SDK.
project(SecureBrowserClient LANGUAGES C CXX)

# Tìm package SDK major 1 đã cài.
find_package(SecureBrowser 1 CONFIG REQUIRED)
if(NOT SecureBrowser_WITH_BUNDLED_CEF)
    # Ví dụ cần helper và tài nguyên CEF đi kèm với SDK.
    message(FATAL_ERROR "This example requires the Secure Browser package with bundled CEF.")
endif()

# Tạo executable browser_client từ điểm vào C.
add_executable(browser_client main.c)

# Lấy public header và liên kết với thư viện động từ package SDK.
target_link_libraries(browser_client PRIVATE SecureBrowser::shared)

# Yêu cầu chuẩn C11 trở lên khi biên dịch ví dụ.
target_compile_features(browser_client PRIVATE c_std_11)

# Đưa đường dẫn helper và resources vào main.c để khởi tạo CEF.
target_compile_definitions(browser_client PRIVATE
    SB_CLIENT_SUBPROCESS="$<TARGET_FILE:SecureBrowser::subprocess>"
    SB_CLIENT_RUNTIME_DIR="${SecureBrowser_RUNTIME_DIR}")
