cmake_minimum_required(VERSION 3.24)
project(SecureBrowserAdBlockTests LANGUAGES CXX)

enable_testing()
add_subdirectory(.. adblock)

add_executable(adblock_rule_matcher_test rule_matcher_test.cpp)
target_include_directories(adblock_rule_matcher_test PRIVATE ..)
target_link_libraries(adblock_rule_matcher_test PRIVATE secure_browser_adblock)
add_test(NAME adblock_rule_matcher COMMAND adblock_rule_matcher_test "${CMAKE_CURRENT_SOURCE_DIR}/sample.rules")

find_package(Threads REQUIRED)
add_executable(adblock_rule_loader_test rule_loader_test.cpp)
target_include_directories(adblock_rule_loader_test PRIVATE ..)
target_link_libraries(adblock_rule_loader_test PRIVATE secure_browser_adblock Threads::Threads)
add_test(NAME adblock_rule_loader COMMAND adblock_rule_loader_test)
