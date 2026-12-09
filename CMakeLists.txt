# Yêu cầu CMake 3.24 trở lên cho project mở từ thư mục gốc.
cmake_minimum_required(VERSION 3.24)

# Khai báo project và kiểm tra compiler C, C++.
project(SecureBrowserDemo LANGUAGES C CXX)

# Thêm project SDK vào build tree. Qt client có project CMake riêng.
add_subdirectory(secure-browser-sdk)
