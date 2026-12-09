# Cho phép configure SDK độc lập bằng CMake 3.24 trở lên.
cmake_minimum_required(VERSION 3.24)

# Khai báo tên, phiên bản SDK và hai ngôn ngữ dùng khi build.
project(SecureBrowserSDK VERSION 1.1.0 LANGUAGES C CXX)

# Lấy các đường dẫn cài đặt như CMAKE_INSTALL_LIBDIR và CMAKE_INSTALL_BINDIR.
include(GNUInstallDirs)

# Nạp các hàm để sinh file cấu hình và kiểm tra phiên bản của package.
include(CMakePackageConfigHelpers)

# Tìm cấu hình thread của toolchain và cung cấp target Threads::Threads.
find_package(Threads REQUIRED)

# Quyết định có biên dịch browser API và phần tích hợp CEF hay không.
option(SB_BUILD_BROWSER "Build the CEF browser SDK" ON)

# Quyết định có cài CEF runtime và tài nguyên vào cùng prefix SDK hay không.
option(SB_BUNDLE_CEF "Install the CEF runtime with the browser SDK" OFF)

# Bundle CEF yêu cầu SDK có phần browser.
if(SB_BUNDLE_CEF AND NOT SB_BUILD_BROWSER)
    message(FATAL_ERROR "SB_BUNDLE_CEF requires SB_BUILD_BROWSER=ON.")
endif()

# Các file C API và AdBlock được biên dịch ở mọi cấu hình.
set(SDK_SOURCES
    src/api/sdk_api.cpp
    src/api/adblock_api.cpp
    src/adblock/engine.cpp
    src/adblock/rule_parser.cpp
    src/adblock/rule_matcher.cpp
    src/adblock/url.cpp)

if(SB_BUILD_BROWSER)
    # Tìm bản CEF đã giải nén và khai báo các target CEF.
    include(cmake/cef.cmake)

    # Lấy header và thư viện X11 để tạo và resize cửa sổ Chromium con.
    find_package(X11 REQUIRED)

    # Ghép browser API và các lớp tích hợp CEF vào danh sách source chung.
    list(APPEND SDK_SOURCES
        src/api/browser_api.cpp
        src/browser/runtime.cpp
        src/browser/browser_manager.cpp
        src/browser/cef_adapter.cpp)
endif()

# Tạo thư viện tĩnh và thư viện động từ cùng danh sách source.
add_library(secure_browser_static STATIC ${SDK_SOURCES})
add_library(secure_browser_shared SHARED ${SDK_SOURCES})
foreach(target secure_browser_static secure_browser_shared)
    # Đặt chuẩn tối thiểu C++17 cho phần SDK core.
    target_compile_features(${target} PRIVATE cxx_std_17)

    # Đưa phiên bản project vào mã trả về của sb_sdk_version().
    target_compile_definitions(${target} PRIVATE SB_SDK_VERSION="${PROJECT_VERSION}")

    # Consumer đọc header từ source khi build trực tiếp và từ prefix sau khi cài.
    target_include_directories(${target} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

    # Liên kết dependency về thread được CMake tìm cho toolchain hiện tại.
    target_link_libraries(${target} PRIVATE Threads::Threads)

    # Ẩn symbol C++ mặc định và sinh mã độc lập vị trí cho các object.
    set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON POSITION_INDEPENDENT_CODE ON)
endforeach()

# Bổ sung flags, header và dependency cho các target khi bật browser.
if(SB_BUILD_BROWSER)
    foreach(target secure_browser_static secure_browser_shared)
        # CEF wrapper cần C++20. Macro bật các thành phần CEF bên trong SDK.
        target_compile_features(${target} PRIVATE cxx_std_20)
        target_compile_definitions(${target} PRIVATE SB_WITH_CEF)

        # Đọc header của bản CEF đã chọn dưới dạng system include.
        target_include_directories(${target} SYSTEM PRIVATE "${CEF_ROOT}")

        # Dùng wrapper C++, binary libcef.so, X11 và thư viện nạp động của nền tảng.
        target_link_libraries(${target} PRIVATE libcef_dll_wrapper SecureBrowser::cef X11::X11 ${CMAKE_DL_LIBS})
    endforeach()

    # Giữ libcef trong dependency trực tiếp của ứng dụng để nạp trước libc.
    target_link_libraries(secure_browser_shared INTERFACE
        "-Wl,--push-state,--no-as-needed" SecureBrowser::cef "-Wl,--pop-state")

    # Build executable riêng để CEF chạy các tiến trình con.
    add_executable(secure_browser_subprocess examples/cef_subprocess.cpp)

    # Cung cấp tên target có namespace khi dùng SDK trong cùng build tree.
    add_executable(SecureBrowser::subprocess ALIAS secure_browser_subprocess)

    # Biên dịch helper bằng C++20 với header CEF.
    target_compile_features(secure_browser_subprocess PRIVATE cxx_std_20)
    target_include_directories(secure_browser_subprocess SYSTEM PRIVATE "${CEF_ROOT}")

    # Liên kết helper với CEF và wrapper mà không cần link qua thư viện SDK.
    target_link_libraries(secure_browser_subprocess PRIVATE libcef_dll_wrapper SecureBrowser::cef ${CMAKE_DL_LIBS})

    # Mặc định, SDK đã cài tìm libcef trong thư mục Release của bản CEF bên ngoài.
    set_target_properties(secure_browser_shared PROPERTIES INSTALL_RPATH "${CEF_ROOT}/Release")

    # Export helper dưới tên subprocess và tìm libcef cạnh helper qua $ORIGIN.
    set_target_properties(secure_browser_subprocess PROPERTIES
        EXPORT_NAME subprocess BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")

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

        # Đặt hướng dẫn sử dụng ở gốc package và chép ví dụ C vào thư mục share.
        install(FILES CLIENT_GUIDE.md DESTINATION . RENAME README.md)
        install(DIRECTORY examples/bundled_client/
            DESTINATION "${CMAKE_INSTALL_DATADIR}/SecureBrowser/examples/bundled_client")
    else()
        # Lưu vị trí CEF để config của package tìm lại bản bên ngoài.
        set(SB_EXTERNAL_CEF_ROOT "${CEF_ROOT}")
    endif()
endif()

# Đặt tên file, tên target khi export và phiên bản ABI của shared library.
set_target_properties(secure_browser_shared PROPERTIES OUTPUT_NAME secure_browser
    EXPORT_NAME shared VERSION ${PROJECT_VERSION} SOVERSION 1)

# Đặt tên archive tĩnh và tên target của nó trong package.
set_target_properties(secure_browser_static PROPERTIES OUTPUT_NAME secure_browser_static EXPORT_NAME static)

# SB_EXPORTS dùng khi build shared library. Consumer nhận SB_SHARED qua target.
target_compile_definitions(secure_browser_shared PRIVATE SB_SHARED SB_EXPORTS INTERFACE SB_SHARED)

# Tạo tên có namespace để dùng hai thư viện ngay trong build tree.
add_library(SecureBrowser::static ALIAS secure_browser_static)
add_library(SecureBrowser::shared ALIAS secure_browser_shared)

# Cài hai thư viện và đưa chúng vào tập target sẽ được export.
install(TARGETS secure_browser_static secure_browser_shared EXPORT SecureBrowserTargets)

# Cài các header dùng chung trước. Header browser chỉ đi cùng bản có CEF.
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} PATTERN "browser.h" EXCLUDE)
if(SB_BUILD_BROWSER)
    install(FILES include/secure_browser/browser.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/secure_browser)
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
