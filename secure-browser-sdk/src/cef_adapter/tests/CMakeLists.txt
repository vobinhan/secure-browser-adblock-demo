cmake_minimum_required(VERSION 3.24)
project(SecureBrowserRequestTests LANGUAGES C CXX)

find_package(SecureBrowser 2.3 CONFIG REQUIRED)
if(NOT SecureBrowser_WITH_BROWSER)
    message(FATAL_ERROR "The request tests require the browser SDK package.")
endif()
set(CEF_ROOT "" CACHE PATH "CEF distribution used to build the SDK package")
if(NOT EXISTS "${CEF_ROOT}/include/cef_request.h")
    message(FATAL_ERROR "Set CEF_ROOT to the CEF distribution used to build the SDK package.")
endif()

enable_testing()
set(ruleFixture "${CMAKE_CURRENT_SOURCE_DIR}/../../security_manager/adblock/tests/sample.rules")
add_executable(cef_request_handler_test cef_request_handler_test.cpp)
target_compile_features(cef_request_handler_test PRIVATE cxx_std_20)
target_compile_definitions(cef_request_handler_test PRIVATE SB_WITH_CEF)
target_include_directories(cef_request_handler_test PRIVATE ../.. ../../../include)
target_include_directories(cef_request_handler_test SYSTEM PRIVATE "${CEF_ROOT}")
target_link_libraries(cef_request_handler_test PRIVATE SecureBrowser::static)
add_test(NAME cef_request_handler COMMAND cef_request_handler_test)

add_executable(cef_address_change_test cef_address_change_test.cpp)
target_compile_features(cef_address_change_test PRIVATE cxx_std_20)
target_compile_definitions(cef_address_change_test PRIVATE WRAPPING_CEF_SHARED)
target_include_directories(cef_address_change_test PRIVATE ../..)
target_include_directories(cef_address_change_test SYSTEM PRIVATE "${CEF_ROOT}")
target_link_libraries(cef_address_change_test PRIVATE SecureBrowser::static)
add_test(NAME cef_address_change COMMAND cef_address_change_test)

foreach(linkage static shared)
    add_executable(browser_adblock_api_${linkage} browser_adblock_api_test.c)
    target_compile_features(browser_adblock_api_${linkage} PRIVATE c_std_99)
    target_link_libraries(browser_adblock_api_${linkage} PRIVATE SecureBrowser::${linkage})
    add_test(NAME browser_adblock_api_${linkage}
        COMMAND browser_adblock_api_${linkage} "${ruleFixture}")

    add_executable(standalone_adblock_api_${linkage}
        ../../security_manager/adblock/tests/adblock_c_api_test.c)
    target_compile_features(standalone_adblock_api_${linkage} PRIVATE c_std_99)
    target_link_libraries(standalone_adblock_api_${linkage} PRIVATE SecureBrowser::adblock_${linkage})
    add_test(NAME standalone_adblock_api_${linkage}
        COMMAND standalone_adblock_api_${linkage} "${ruleFixture}")
endforeach()
