cmake_minimum_required(VERSION 3.24)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    project(SecureBrowserApp LANGUAGES CXX)
endif()

if(NOT TARGET SecureBrowser::static)
    find_package(SecureBrowser 1 CONFIG REQUIRED)
endif()
if(NOT TARGET SecureBrowser::subprocess OR NOT TARGET SecureBrowser::cef)
    message(FATAL_ERROR "Install the SecureBrowser SDK with SB_BUILD_BROWSER=ON.")
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
add_subdirectory(ui)

get_target_property(cefLibrary SecureBrowser::cef IMPORTED_LOCATION)
get_filename_component(cefRelease "${cefLibrary}" DIRECTORY)
set(runtimeDir "${CMAKE_CURRENT_BINARY_DIR}/bin")
file(MAKE_DIRECTORY "${runtimeDir}")
foreach(asset chrome-sandbox libcef.so libvk_swiftshader.so libvulkan.so.1
              v8_context_snapshot.bin vk_swiftshader_icd.json)
    file(CREATE_LINK "${cefRelease}/${asset}" "${runtimeDir}/${asset}" SYMBOLIC)
endforeach()
foreach(asset chrome_100_percent.pak chrome_200_percent.pak resources.pak icudtl.dat locales)
    file(CREATE_LINK "${cefRelease}/../Resources/${asset}" "${runtimeDir}/${asset}" SYMBOLIC)
endforeach()

add_custom_target(secure_browser_app_runtime
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:SecureBrowser::subprocess>" "${runtimeDir}/secure_browser_subprocess"
    DEPENDS SecureBrowser::subprocess
    VERBATIM)
add_dependencies(secure_browser_demo secure_browser_app_runtime)
configure_file(adblock.rules "${runtimeDir}/adblock.rules" COPYONLY)
