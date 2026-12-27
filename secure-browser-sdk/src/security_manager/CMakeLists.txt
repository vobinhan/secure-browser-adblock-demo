cmake_minimum_required(VERSION 3.24)
project(SecureBrowserSecurityManager LANGUAGES CXX)

if(NOT TARGET secure_browser_adblock)
    add_subdirectory(adblock)
endif()

# Keep the dispatcher linkable from either SDK library.
find_package(Threads REQUIRED)
add_library(secure_browser_security_manager_objects OBJECT
    security_manager_adapter.cpp rule_index.cpp verification_worker.cpp)
add_library(secure_browser_security_manager STATIC $<TARGET_OBJECTS:secure_browser_security_manager_objects>)
target_compile_features(secure_browser_security_manager_objects PRIVATE cxx_std_17)
target_link_libraries(secure_browser_security_manager_objects PRIVATE Threads::Threads)
target_compile_features(secure_browser_security_manager PUBLIC cxx_std_17)
target_include_directories(secure_browser_security_manager PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(secure_browser_security_manager PUBLIC secure_browser_adblock PRIVATE Threads::Threads)
set_target_properties(secure_browser_security_manager_objects PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
