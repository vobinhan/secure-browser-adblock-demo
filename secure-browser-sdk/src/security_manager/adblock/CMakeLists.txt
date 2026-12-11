cmake_minimum_required(VERSION 3.24)
project(SecureBrowserAdBlock LANGUAGES CXX)

add_library(secure_browser_adblock_objects OBJECT
    rule_loader.cpp
    rule_matcher.cpp
    rule_parser.cpp
    url.cpp)
target_compile_features(secure_browser_adblock_objects PRIVATE cxx_std_17)
set_target_properties(secure_browser_adblock_objects PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)

# Internal archive for the security manager and source-based tests.
add_library(secure_browser_adblock STATIC $<TARGET_OBJECTS:secure_browser_adblock_objects>)
target_compile_features(secure_browser_adblock PUBLIC cxx_std_17)
