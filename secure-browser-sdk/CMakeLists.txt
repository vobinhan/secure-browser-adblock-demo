# Cho phép configure SDK độc lập bằng CMake 3.24 trở lên.
cmake_minimum_required(VERSION 3.24)

# Khai báo tên, phiên bản SDK và hai ngôn ngữ dùng khi build.
project(SecureBrowserSDK VERSION 2.1.0 LANGUAGES C CXX)

# Lấy các đường dẫn cài đặt như CMAKE_INSTALL_LIBDIR và CMAKE_INSTALL_BINDIR.
include(GNUInstallDirs)

# Nạp các hàm để sinh file cấu hình và kiểm tra phiên bản của package.
include(CMakePackageConfigHelpers)

# Quyết định có biên dịch browser API và phần tích hợp CEF hay không.
option(SB_BUILD_BROWSER "Build the CEF browser SDK" ON)

# Quyết định có cài CEF runtime và tài nguyên vào cùng prefix SDK hay không.
option(SB_BUNDLE_CEF "Install the CEF runtime with the browser SDK" OFF)

# Bundle CEF yêu cầu SDK có phần browser.
if(SB_BUNDLE_CEF AND NOT SB_BUILD_BROWSER)
    message(FATAL_ERROR "SB_BUNDLE_CEF requires SB_BUILD_BROWSER=ON.")
endif()

# Các module dùng chung cách biên dịch object và tạo archive nội bộ.
include(cmake/sdk-modules.cmake)

function(sb_add_security_modules)
    # Nhúng object tĩnh vào SDK và build thêm shared AdBlock cho package.
    set(BUILD_SHARED_LIBS OFF)
    set(SB_PACKAGE_ADBLOCK ON)
    add_subdirectory(src/security_manager)
endfunction()

if(SB_BUILD_BROWSER)
    # Tìm cấu hình thread cho runtime.
    find_package(Threads REQUIRED)

    # Tìm bản CEF đã giải nén và khai báo các target CEF.
    include(cmake/cef.cmake)

    # Lấy header và thư viện X11 để tạo và resize cửa sổ Chromium con.
    find_package(X11 REQUIRED)

    sb_add_security_modules()
    add_subdirectory(src/cef_runtime)
    add_subdirectory(src/cef_adapter)
    add_subdirectory(src/browser_manager)
endif()

# Core chứa C API và định nghĩa instance SDK ở mọi cấu hình.
add_subdirectory(src/sdk_core)

# Gom object trực tiếp vào SDK để archive công khai chứa phần triển khai.
add_library(secure_browser_static STATIC $<TARGET_OBJECTS:secure_browser_sdk_core_objects>)
add_library(secure_browser_shared SHARED $<TARGET_OBJECTS:secure_browser_sdk_core_shared_objects>)

foreach(target secure_browser_static secure_browser_shared)
    # Consumer đọc header từ source khi build trực tiếp và từ prefix sau khi cài.
    target_include_directories(${target} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
endforeach()

# Gom module CEF và các dependency runtime vào SDK browser.
if(SB_BUILD_BROWSER)
    foreach(target secure_browser_static secure_browser_shared)
        target_sources(${target} PRIVATE
            $<TARGET_OBJECTS:secure_browser_cef_runtime_objects>
            $<TARGET_OBJECTS:secure_browser_browser_manager_objects>
            $<TARGET_OBJECTS:secure_browser_cef_adapter_objects>
            $<TARGET_OBJECTS:secure_browser_security_manager_objects>
            $<TARGET_OBJECTS:secure_browser_adblock_objects>)

        # Liên kết dependency của CEF runtime và cửa sổ X11.
        target_link_libraries(${target} PRIVATE
            Threads::Threads libcef_dll_wrapper SecureBrowser::cef X11::X11 ${CMAKE_DL_LIBS})
    endforeach()

    # Giữ libcef trong dependency trực tiếp của ứng dụng để nạp trước libc.
    target_link_libraries(secure_browser_shared INTERFACE
        "-Wl,--push-state,--no-as-needed" SecureBrowser::cef "-Wl,--pop-state")

    # Mặc định, SDK đã cài tìm libcef trong thư mục Release của bản CEF bên ngoài.
    set_target_properties(secure_browser_shared PROPERTIES INSTALL_RPATH "${CEF_ROOT}/Release")

    # Cài wrapper và helper, đồng thời đưa cả hai vào tập target của package.
    install(TARGETS libcef_dll_wrapper EXPORT SecureBrowserTargets)
    install(TARGETS secure_browser_subprocess EXPORT SecureBrowserTargets)
    if(SB_BUNDLE_CEF)
        # Tính đường dẫn tương đối từ thư mục lib sang thư mục chứa CEF runtime.
        file(RELATIVE_PATH runtimeFromLibrary "${CMAKE_INSTALL_FULL_LIBDIR}"
            "${CMAKE_INSTALL_FULL_BINDIR}")

        # Để libsecure_browser.so tìm được CEF khi di chuyển cả thư mục package.
        set_target_properties(secure_browser_shared PROPERTIES
            INSTALL_RPATH "$ORIGIN/${runtimeFromLibrary}")

        # Lấy danh sách binary từ CEF, tách chrome-sandbox để cài có quyền thực thi.
        set(runtimeBinaries ${CEF_BINARY_FILES})
        list(REMOVE_ITEM runtimeBinaries chrome-sandbox)

        # Đổi tên file trong danh sách thành đường dẫn tới bản CEF đã giải nén.
        list(TRANSFORM runtimeBinaries PREPEND "${CEF_ROOT}/Release/")

        # Cài binary runtime, sandbox helper và nội dung thư mục Resources vào bin.
        install(FILES ${runtimeBinaries} DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(PROGRAMS "${CEF_ROOT}/Release/chrome-sandbox" DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(DIRECTORY "${CEF_ROOT}/Resources/" DESTINATION ${CMAKE_INSTALL_BINDIR})

        # Kèm thông tin giấy phép và tài liệu gốc của CEF.
        install(FILES "${CEF_ROOT}/LICENSE.txt" "${CEF_ROOT}/CREDITS.html" "${CEF_ROOT}/README.txt"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/SecureBrowser/cef")

        # Đặt hướng dẫn sử dụng ở gốc package.
        install(FILES CLIENT_GUIDE.md DESTINATION . RENAME README.md)
    else()
        # Lưu vị trí CEF để config của package tìm lại bản bên ngoài.
        set(SB_EXTERNAL_CEF_ROOT "${CEF_ROOT}")
    endif()
endif()

# Đặt tên file, tên target khi export và giữ SONAME cho ABI.
set_target_properties(secure_browser_shared PROPERTIES OUTPUT_NAME secure_browser
    EXPORT_NAME shared SOVERSION ${PROJECT_VERSION_MAJOR})

# Đặt tên archive tĩnh và tên target của nó trong package.
set_target_properties(secure_browser_static PROPERTIES OUTPUT_NAME secure_browser_static EXPORT_NAME static)

# Consumer nhận SB_SHARED qua target. Core cấu hình macro export khi biên dịch.
target_compile_definitions(secure_browser_shared INTERFACE SB_SHARED)

# Tạo tên có namespace để dùng hai thư viện ngay trong build tree.
add_library(SecureBrowser::static ALIAS secure_browser_static)
add_library(SecureBrowser::shared ALIAS secure_browser_shared)

# Cài hai thư viện và đưa chúng vào tập target sẽ được export.
install(TARGETS secure_browser_static secure_browser_shared EXPORT SecureBrowserTargets)

# Cài header của các API do package SDK cung cấp.
install(FILES include/secure_browser/secure_browser.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/secure_browser)
if(SB_BUILD_BROWSER)
    install(FILES include/secure_browser/browser.h include/secure_browser/adblock.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/secure_browser)
    install(FILES include/secure_browser_adblock/adblock.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/secure_browser_adblock)
    set_target_properties(secure_browser_adblock PROPERTIES EXPORT_NAME adblock_static)
    set_target_properties(secure_browser_adblock_shared PROPERTIES EXPORT_NAME adblock_shared)
    add_library(SecureBrowser::adblock_static ALIAS secure_browser_adblock)
    add_library(SecureBrowser::adblock_shared ALIAS secure_browser_adblock_shared)
    install(TARGETS secure_browser_adblock secure_browser_adblock_shared EXPORT SecureBrowserTargets)
endif()

# Cài metadata để find_package() khôi phục các target SecureBrowser::...
install(EXPORT SecureBrowserTargets NAMESPACE SecureBrowser::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser)

# Sinh file Config từ template với đường dẫn runtime tính theo prefix cài.
configure_package_config_file(cmake/SecureBrowserConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser
    PATH_VARS CMAKE_INSTALL_BINDIR)

# Sinh file kiểm tra phiên bản yêu cầu cùng major với gói cài đặt.
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfigVersion.cmake"
    COMPATIBILITY SameMajorVersion)

# Cài cả hai file cạnh SecureBrowserTargets.cmake để client tìm được package.
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser)
