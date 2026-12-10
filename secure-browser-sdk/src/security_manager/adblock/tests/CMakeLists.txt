cmake_minimum_required(VERSION 3.24)
project(SecureBrowserAdBlockTests LANGUAGES C CXX)

enable_testing()
add_subdirectory(.. adblock)

add_executable(adblock_c_api_test adblock_c_api_test.c)
target_compile_features(adblock_c_api_test PRIVATE c_std_99)
target_link_libraries(adblock_c_api_test PRIVATE secure_browser_adblock)
add_test(NAME adblock_c_api COMMAND adblock_c_api_test "${CMAKE_CURRENT_SOURCE_DIR}/sample.rules")

# The loader test uses private C++ symbols from the static library.
if(NOT BUILD_SHARED_LIBS)
    find_package(Threads REQUIRED)

    add_executable(adblock_rule_loader_test rule_loader_test.cpp)
    target_compile_features(adblock_rule_loader_test PRIVATE cxx_std_17)
    target_include_directories(adblock_rule_loader_test PRIVATE ..)
    target_link_libraries(adblock_rule_loader_test PRIVATE secure_browser_adblock Threads::Threads)
    add_test(NAME adblock_rule_loader COMMAND adblock_rule_loader_test)
endif()
