# Kiểm tra nền tảng vì module này dùng bản CEF binary dành cho Linux x86_64.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$")
    message(FATAL_ERROR "The CEF browser target currently supports Linux x86_64. Use -DSB_BUILD_BROWSER=OFF for the policy-only SDK.")
endif()

# Cho phép cấu hình bằng -DCEF_ROOT và dùng biến môi trường làm giá trị ban đầu.
set(CEF_ROOT "$ENV{CEF_ROOT}" CACHE PATH "CEF 158 Linux x86_64 binary distribution")
if(NOT CEF_ROOT)
    # Tìm các thư mục CEF 158 minimal cạnh source SDK.
    file(GLOB cefCandidates LIST_DIRECTORIES TRUE
        "${CMAKE_CURRENT_LIST_DIR}/../../third_party/cef_binary_158*_linux64_minimal")

    # Chỉ tự chọn nếu kết quả tìm kiếm xác định được đúng một bản CEF.
    list(LENGTH cefCandidates cefCount)
    if(cefCount EQUAL 1)
        list(GET cefCandidates 0 CEF_ROOT)
    endif()
endif()

# Xác nhận có cả module FindCEF và thư viện Chromium đã được build sẵn.
if(NOT EXISTS "${CEF_ROOT}/cmake/FindCEF.cmake" OR NOT EXISTS "${CEF_ROOT}/Release/libcef.so")
    message(FATAL_ERROR "Set -DCEF_ROOT to the extracted CEF 158 Linux x86_64 distribution.")
endif()

# Chuẩn hóa vị trí CEF và ưu tiên module FindCEF đi kèm đúng bản phân phối.
get_filename_component(CEF_ROOT "${CEF_ROOT}" REALPATH)
list(PREPEND CMAKE_MODULE_PATH "${CEF_ROOT}/cmake")

# Tắt hỗ trợ X11 cho các sample và test của CEF trước khi nạp module FindCEF.
set(CEF_TESTS_USE_X11 OFF)
find_package(CEF REQUIRED)

# Build wrapper C++ vào cef-wrapper/ với mã có thể link vào thư viện động.
add_subdirectory("${CEF_LIBCEF_DLL_WRAPPER_PATH}" cef-wrapper)
set_target_properties(libcef_dll_wrapper PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Tạo target dùng chung trỏ tới libcef.so đã có trong bản phân phối CEF.
add_library(SecureBrowser::cef SHARED IMPORTED GLOBAL)
set_target_properties(SecureBrowser::cef PROPERTIES IMPORTED_LOCATION "${CEF_LIB_RELEASE}")
