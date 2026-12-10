cmake_minimum_required(VERSION 3.24)
project(SecureBrowserAdBlock VERSION 1.0.0 LANGUAGES CXX)

function(sb_add_adblock_library target libraryType)
    add_library(${target}_objects OBJECT
        adblock_api.cpp
        rule_loader.cpp
        rule_matcher.cpp
        rule_parser.cpp
        url.cpp)
    add_library(${target} ${libraryType} $<TARGET_OBJECTS:${target}_objects>)

    set(adBlockIncludeDir "${CMAKE_CURRENT_SOURCE_DIR}/../../../include")
    target_compile_features(${target}_objects PRIVATE cxx_std_17)
    target_include_directories(${target}_objects PRIVATE "${adBlockIncludeDir}")
    target_include_directories(${target} PUBLIC
        $<BUILD_INTERFACE:${adBlockIncludeDir}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    set_target_properties(${target}_objects PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    set_target_properties(${target} PROPERTIES OUTPUT_NAME secure_browser_adblock)

    if(libraryType STREQUAL "SHARED")
        target_compile_definitions(${target}_objects PRIVATE SB_ADBLOCK_EXPORTS SB_ADBLOCK_SHARED)
        target_compile_definitions(${target} INTERFACE SB_ADBLOCK_SHARED)
        set_target_properties(${target} PROPERTIES SOVERSION "${PROJECT_VERSION_MAJOR}")
    endif()
endfunction()

# Build one library when configuring the module by itself.
if(BUILD_SHARED_LIBS)
    sb_add_adblock_library(secure_browser_adblock SHARED)
else()
    sb_add_adblock_library(secure_browser_adblock STATIC)
endif()

if(SB_PACKAGE_ADBLOCK)
    sb_add_adblock_library(secure_browser_adblock_shared SHARED)
endif()
