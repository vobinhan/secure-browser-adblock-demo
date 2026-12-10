cmake_minimum_required(VERSION 3.24)
project(SecureBrowserSecurityManagerTests LANGUAGES CXX)

enable_testing()
add_subdirectory(.. security_manager)

add_executable(security_manager_adapter_test security_manager_adapter_test.cpp)
target_link_libraries(security_manager_adapter_test PRIVATE secure_browser_security_manager)
add_test(NAME security_manager_adapter
    COMMAND security_manager_adapter_test "${CMAKE_CURRENT_SOURCE_DIR}/../adblock/tests/sample.rules")
