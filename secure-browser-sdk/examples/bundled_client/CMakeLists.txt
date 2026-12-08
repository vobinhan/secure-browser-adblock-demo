cmake_minimum_required(VERSION 3.24)
project(SecureBrowserClient LANGUAGES C CXX)

find_package(SecureBrowser 1 CONFIG REQUIRED)
if(NOT SecureBrowser_WITH_BUNDLED_CEF)
    message(FATAL_ERROR "This example requires the Secure Browser package with bundled CEF.")
endif()

add_executable(browser_client main.c)
target_link_libraries(browser_client PRIVATE SecureBrowser::shared)
target_compile_features(browser_client PRIVATE c_std_11)
target_compile_definitions(browser_client PRIVATE
    SB_CLIENT_SUBPROCESS="$<TARGET_FILE:SecureBrowser::subprocess>"
    SB_CLIENT_RUNTIME_DIR="${SecureBrowser_RUNTIME_DIR}")
