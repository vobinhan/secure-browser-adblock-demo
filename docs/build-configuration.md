# Cấu hình build Secure Browser SDK và các client

> Tài liệu lưu lại thiết kế và kiểm thử của SDK 1.x. SDK 2.0 đã gỡ AdBlock. Dùng [hướng dẫn build hiện tại](build-commands.md) và [bối cảnh dự án](../PROJECT_CONTEXT.md) khi làm việc với source hiện tại. [Mã nguồn SDK 1.x](https://github.com/vobinhan/secure-browser-adblock-demo/tree/54abf3320c8d6c0e0a1c55f82868f7b98f462d00).

Repo có hai project CMake chính. Project SDK tạo thư viện tĩnh và thư viện động, rồi cài chúng cùng header và metadata CMake. Project Qt tìm package đã cài, sinh header giao diện và liên kết executable với SDK. Ví dụ C và demo Rust cũng dùng package đã cài. Demo Python nạp thư viện động lúc chạy. [SDK CMake](../secure-browser-sdk/CMakeLists.txt) · [Qt CMake](../secure-browser-client-qt/CMakeLists.txt) · [Lệnh build](build-commands.md)

## 1. Sơ đồ từ file cấu hình đến đầu ra

Mũi tên từ A đến B cho biết A cung cấp cấu hình, dữ liệu hoặc file đầu vào cho B.

```mermaid
flowchart TB
    subgraph SDK["1. Configure và build SDK"]
        Root["CMakeLists.txt ở root<br/>điểm vào tùy chọn"]
        Rebuild["scripts/rebuild-sdk.sh"]
        SDKConfig["secure-browser-sdk/CMakeLists.txt"]
        Core["src/api + src/adblock"]
        Browser["src/browser + browser_api.cpp"]
        CefConfig["cmake/cef.cmake"]
        CefFiles["third_party CEF<br/>FindCEF.cmake, wrapper source, libcef.so"]
        SdkGraph["CMake sinh build.ninja"]
        SdkOutput["Ninja tạo libsecure_browser_static.a<br/>và libsecure_browser.so.1.1.0"]
        Helper["Browser build tạo<br/>secure_browser_subprocess"]
        Root -->|add_subdirectory| SDKConfig
        Rebuild -->|cmake -S secure-browser-sdk| SDKConfig
        Core --> SdkGraph
        SDKConfig --> SdkGraph
        SDKConfig -->|SB_BUILD_BROWSER=ON| CefConfig
        CefFiles --> CefConfig
        CefConfig --> SdkGraph
        Browser -->|chỉ browser build| SdkGraph
        SdkGraph --> SdkOutput
        SdkGraph -->|chỉ browser build| Helper
    end

    subgraph Install["2. Install SDK thành CMake package"]
        Template["SecureBrowserConfig.cmake.in"]
        Metadata["CMake sinh Config, ConfigVersion<br/>và file export Targets"]
        InstallCmd["scripts/install-sdk.sh<br/>gọi cmake --install"]
        Stage["stage/secure-browser-sdk-browser-1.1.0-linux-x86_64/<br/>include/ + lib/ + bin/"]
        Template -->|configure_package_config_file| Metadata
        Metadata --> InstallCmd
        InstallCmd --> Stage
    end

    SDKConfig --> Metadata
    SdkOutput --> InstallCmd
    Helper --> InstallCmd
    CefFiles -->|SB_BUNDLE_CEF=ON cài runtime và resources| InstallCmd

    subgraph APP["3. Configure và build Qt client"]
        Preset["secure-browser-client-qt/CMakePresets.json"]
        QtConfig["secure-browser-client-qt/CMakeLists.txt"]
        UI["ui/mainwindow.ui"]
        QtGraph["CMake sinh build.ninja của client"]
        UIHeader["AUTOUIC sinh ui_mainwindow.h"]
        QtBin["bin/secure_browser_qt_client"]
        Import["cmake/ImportEasyList.cmake"]
        Rules["bin/easylist.rules"]
        Preset -->|Ninja, Debug, CMAKE_PREFIX_PATH| QtConfig
        QtConfig --> QtGraph
        QtGraph -->|Ninja chạy AUTOUIC| UIHeader
        UI --> UIHeader
        UIHeader -->|biên dịch mainwindow.cpp| QtBin
        QtGraph -->|Ninja compile và link| QtBin
        QtGraph -->|custom command| Import
        Import --> Rules
        Rules -->|dependency của target| QtBin
    end
    Stage -->|find_package SecureBrowser| QtConfig
    Stage -->|SecureBrowser::shared và libcef.so| QtBin
```

Nếu chạy `cmake -S .`, CMake đọc file ở root rồi vào thư mục SDK qua `add_subdirectory(secure-browser-sdk)`. Nếu chạy `cmake -S secure-browser-sdk`, CMake đọc trực tiếp project SDK. Cả hai đường đều dùng cùng thiết lập target SDK. File ở root chỉ thêm SDK, nên Qt client vẫn được configure và build riêng. [CMake ở root](../CMakeLists.txt) · [CMake của SDK](../secure-browser-sdk/CMakeLists.txt)

| Giai đoạn | CMake hoặc công cụ thực hiện gì | File thấy được |
| --- | --- | --- |
| Configure và generate | `cmake -S <source> -B <build> -G Ninja` đọc `CMakeLists.txt`, tìm dependency, tạo target và sinh lệnh cho Ninja. | `CMakeCache.txt`, `build.ninja`, `cmake_install.cmake`. Project SDK còn sinh `SecureBrowserConfig.cmake` và `SecureBrowserConfigVersion.cmake`. |
| Build | `cmake --build <build>` gọi Ninja. Compiler tạo object `.o`, công cụ lưu trữ tạo archive `.a`, linker tạo `.so` hoặc executable. Custom command có thể tạo dữ liệu như `easylist.rules`. | SDK tạo `.a`, `.so` và subprocess nếu build browser. Qt tạo header UIC, executable và rule. |
| Install | `cmake --install <build> --prefix <prefix>` chạy quy tắc cài đặt đã sinh từ `install(...)`. Bước này lấy file đã build. | Header, thư viện, CMake package trong prefix. Bản bundled còn có CEF runtime, subprocess và tài nguyên. |
| Run | Hệ điều hành nạp các shared library theo metadata của executable. Ứng dụng dùng đường dẫn runtime để CEF tìm subprocess và resources. | Trình duyệt khởi động từ executable đã liên kết. Qt đọc `bin/easylist.rules` hoặc file được chỉ định qua `--rules`. |

## 2. Cú pháp CMake dùng chung trong repo

| Cú pháp | Cách đọc trong source |
| --- | --- |
| `command(arg1 arg2 ...)` | Tên lệnh theo sau là dấu ngoặc và các đối số. Có thể xuống dòng giữa đối số. `#` bắt đầu comment ở ngoài chuỗi. |
| `set(NAME value)`, `${NAME}` | Gán biến và lấy giá trị. Dùng `"${NAME}"` để giữ đường dẫn có khoảng trắng trong một đối số. |
| `set(NAME "" CACHE FILEPATH "mô tả")`, `option(NAME "mô tả" ON)` | Khai báo giá trị có thể cấu hình qua `-DNAME=value`. Giá trị cache được lưu theo thư mục build trong `CMakeCache.txt`. `option()` dùng cho cờ bật/tắt. |
| `$ENV{CEF_ROOT}` | Đọc biến môi trường trong lúc CMake chạy. `-DCEF_ROOT=...` đặt biến cache CMake dùng khi configure. |
| `if(...)` / `elseif(...)` / `else()` / `endif()` | Chọn nhánh cấu hình. `NOT`, `AND`, `OR` kết hợp điều kiện. `STREQUAL` so chuỗi, `MATCHES` khớp regex, `EQUAL` so số, `EXISTS` kiểm tra đường dẫn. |
| `list(APPEND SDK_SOURCES ...)`, `foreach(target a b)` | Thêm phần tử vào danh sách và lặp để áp dụng cùng cấu hình lên nhiều target. `${SDK_SOURCES}` được mở rộng thành các đối số riêng khi dùng như trong `add_library()`. |
| `include(file.cmake)` | Chạy file CMake trong ngữ cảnh thư mục hiện tại. SDK dùng để nạp thiết lập CEF. |
| `add_subdirectory(source [binary])` | Thêm một project con vào cùng đồ thị build. Repo dùng ở file root để thêm SDK và ở `cef.cmake` để build wrapper CEF. Đối số `binary` đặt thư mục output của project con. |
| `find_package(Name [version] CONFIG REQUIRED)` | Tìm và đọc `NameConfig.cmake` của package đã cài. `REQUIRED` dừng configure nếu thiếu package phù hợp. Với `find_package(Threads REQUIRED)`, CMake cũng có thể dùng module tìm thư viện. |
| `PRIVATE` / `PUBLIC` / `INTERFACE` | `PRIVATE` thiết lập cho target. `PUBLIC` thiết lập cho target và truyền yêu cầu sang target link với nó. `INTERFACE` chỉ mô tả yêu cầu phía consumer. |
| `$<...>` | Generator expression được CMake đánh giá khi sinh cấu hình theo ngữ cảnh target. Ví dụ `$<TARGET_FILE:SecureBrowser::subprocess>` cho đường dẫn executable subprocess của package. |
| `@NAME@` | Placeholder trong template `.cmake.in`, được CMake thay bằng giá trị khi tạo file cấu hình package. |

`${CMAKE_CURRENT_SOURCE_DIR}` trỏ tới thư mục source đang được CMake xử lý. `${CMAKE_CURRENT_BINARY_DIR}` trỏ tới thư mục build tương ứng. `${CMAKE_CURRENT_LIST_DIR}` trỏ tới thư mục chứa file CMake đang chạy, nên phù hợp để định vị file nằm cạnh module hoặc config đã cài. [CMake SDK](../secure-browser-sdk/CMakeLists.txt) · [Module CEF](../secure-browser-sdk/cmake/cef.cmake) · [CMake Qt client](../secure-browser-client-qt/CMakeLists.txt)

## 3. CMake của SDK

### 3.1. Điểm vào và lựa chọn thành phần

- `cmake_minimum_required(VERSION 3.24)` đặt phiên bản CMake tối thiểu. `project(SecureBrowserSDK VERSION 1.1.0 LANGUAGES C CXX)` đặt tên, phiên bản và bật compiler C/C++. `GNUInstallDirs` cung cấp các biến thư mục cài đặt như `CMAKE_INSTALL_LIBDIR` và `CMAKE_INSTALL_BINDIR`. `CMakePackageConfigHelpers` cung cấp hàm sinh config và file kiểm tra phiên bản. [Đầu file CMake SDK](../secure-browser-sdk/CMakeLists.txt#L2)
- `SDK_SOURCES` ban đầu chứa C API chung và AdBlock. Khi `SB_BUILD_BROWSER=ON`, CMake chạy `include(cmake/cef.cmake)`, tìm X11 và thêm `browser_api.cpp`, runtime, manager và adapter vào danh sách. Phần core đặt yêu cầu C++17, còn nhánh browser nâng target lên C++20 và định nghĩa riêng `SB_WITH_CEF`. [Danh sách source](../secure-browser-sdk/CMakeLists.txt#L28) · [Cấu hình nhánh browser](../secure-browser-sdk/CMakeLists.txt#L75)
- `SB_BUILD_BROWSER` mặc định `ON`, còn `SB_BUNDLE_CEF` mặc định `OFF`. Cờ đầu quyết định có biên dịch phần browser hay không. Cờ sau quyết định có cài kèm CEF runtime và tài nguyên hay không. Bật bundle trong khi tắt browser làm configure dừng bằng `message(FATAL_ERROR ...)`. [Khai báo option](../secure-browser-sdk/CMakeLists.txt#L17)

| `SB_BUILD_BROWSER` | `SB_BUNDLE_CEF` | Kết quả |
| --- | --- | --- |
| `OFF` | `OFF` | SDK core có cả thư viện tĩnh và động, header SDK cơ sở và AdBlock. |
| `ON` | `OFF` | Hai thư viện có browser API, CEF wrapper và subprocess. Gói cài đặt dùng `libcef.so` từ bản CEF bên ngoài. |
| `ON` | `ON` | Hai thư viện có browser API. Gói cài đặt thêm `libcef.so`, các binary runtime, resources, locales, tài liệu và ví dụ C. Đây là gói Qt client yêu cầu. |
| `OFF` | `ON` | Configure lỗi vì bundle cần bản SDK có browser. |

### 3.2. `cmake/cef.cmake` tìm CEF và tạo dependency

1. `CMAKE_SYSTEM_NAME STREQUAL "Linux"` và regex của `CMAKE_SYSTEM_PROCESSOR` giới hạn nhánh browser cho Linux x86_64. `set(CEF_ROOT "$ENV{CEF_ROOT}" CACHE PATH ...)` nhận vị trí CEF qua cache hoặc lấy giá trị môi trường làm giá trị ban đầu. Khi `CEF_ROOT` rỗng, `file(GLOB ...)` tìm bản CEF 158 minimal trong `third_party/`. Chỉ tự chọn nếu có đúng một kết quả. [Kiểm tra nền tảng và tìm CEF](../secure-browser-sdk/cmake/cef.cmake#L2)
2. Sau khi xác nhận có `FindCEF.cmake` và `Release/libcef.so`, `get_filename_component(... REALPATH)` chuẩn hóa đường dẫn. `list(PREPEND CMAKE_MODULE_PATH ...)` cho `find_package(CEF REQUIRED)` tìm module của bản CEF đã giải nén. Module cung cấp các biến như `CEF_LIBCEF_DLL_WRAPPER_PATH`, `CEF_LIB_RELEASE` và `CEF_BINARY_FILES`. [Nạp module CEF](../secure-browser-sdk/cmake/cef.cmake#L21)
3. `add_subdirectory("${CEF_LIBCEF_DLL_WRAPPER_PATH}" cef-wrapper)` đưa source wrapper của CEF vào đồ thị Ninja, tạo `cef-wrapper/libcef_dll_wrapper.a`. `POSITION_INDEPENDENT_CODE ON` cho wrapper dùng được khi liên kết vào shared library. [Target CEF wrapper](../secure-browser-sdk/cmake/cef.cmake#L34)
4. `add_library(SecureBrowser::cef SHARED IMPORTED GLOBAL)` tạo target tham chiếu tới thư viện đã build sẵn. `IMPORTED_LOCATION "${CEF_LIB_RELEASE}"` chỉ file `libcef.so` thật. Ninja biên dịch wrapper C++ và tái sử dụng binary Chromium đã có trong bản phân phối CEF. [Imported target CEF](../secure-browser-sdk/cmake/cef.cmake#L38)

### 3.3. Tạo thư viện, export symbol và tạo subprocess

| Cấu hình trong SDK | Tác động khi compile hoặc link |
| --- | --- |
| `add_library(secure_browser_static STATIC ${SDK_SOURCES})` | Tạo target archive. `OUTPUT_NAME secure_browser_static` cho file `libsecure_browser_static.a` trên Linux. Linker của ứng dụng lấy các object cần dùng từ archive và giải quyết dependency của chúng. |
| `add_library(secure_browser_shared SHARED ${SDK_SOURCES})` | Biên dịch và liên kết shared library. `OUTPUT_NAME secure_browser`, `VERSION 1.1.0` và `SOVERSION 1` tạo file `libsecure_browser.so.1.1.0` và hai symlink `.so.1`, `.so`. |
| `target_include_directories(... PUBLIC $<BUILD_INTERFACE:...> $<INSTALL_INTERFACE:...>)` | Khi dùng trong build tree, compiler lấy header từ source `include/`. Khi dùng package đã cài, consumer lấy header từ `<prefix>/include/`. |
| `target_compile_definitions(... PRIVATE SB_SDK_VERSION="${PROJECT_VERSION}")` | Truyền phiên bản vào lệnh biên dịch SDK. `sb_sdk_version()` đọc macro này. |
| `CXX_VISIBILITY_PRESET hidden`, `VISIBILITY_INLINES_HIDDEN ON`, `SB_EXPORTS` | Mặc định ẩn symbol C++ nội bộ. Shared target định nghĩa `SB_EXPORTS` để `SB_API` đánh dấu các hàm public cần export. `SB_SHARED` cũng được truyền tới consumer của shared target. |
| `target_link_libraries(... PRIVATE Threads::Threads ...)` | Khai báo dependency thread và, với browser build, wrapper CEF, `SecureBrowser::cef`, X11 cùng thư viện nạp động của nền tảng nếu có. |
| `target_link_libraries(secure_browser_shared INTERFACE ...)` | Truyền `SecureBrowser::cef` xuống lệnh link của consumer. Trên Linux, `-Wl,--no-as-needed` giữ `libcef.so` trong dependency trực tiếp của executable. `--push-state` và `--pop-state` giới hạn phạm vi thiết lập linker này. |
| `add_executable(secure_browser_subprocess examples/cef_subprocess.cpp)` | Build helper riêng từ source ví dụ subprocess và link wrapper cùng `libcef.so`. Khi chạy, CEF sử dụng helper này cho tiến trình con. |

Hai target biên dịch cùng danh sách source, nhưng mỗi target có thiết lập và tập object riêng. Archive SDK bản browser vẫn cần các dependency CEF và X11 khi ứng dụng liên kết. [Khai báo target](../secure-browser-sdk/CMakeLists.txt#L52) · [Tên và phiên bản thư viện](../secure-browser-sdk/CMakeLists.txt#L151) · [Khai báo symbol public](../secure-browser-sdk/include/secure_browser/secure_browser.h#L4)

### 3.4. Sinh và cài CMake package

```mermaid
flowchart LR
    Template["SecureBrowserConfig.cmake.in"] -->|configure_package_config_file| Config["SecureBrowserConfig.cmake"]
    Version["project VERSION 1.1.0"] -->|write_basic_package_version_file| Check["SecureBrowserConfigVersion.cmake"]
    Targets["SDK targets static, shared,<br/>subprocess và wrapper nếu có"] -->|install TARGETS và install EXPORT| Export["SecureBrowserTargets.cmake<br/>và Targets-release.cmake"]
    Config --> Package["prefix/lib/cmake/SecureBrowser/"]
    Check --> Package
    Export --> Package
    Package -->|find_package SecureBrowser 1.1 CONFIG REQUIRED| Client["Qt client CMakeLists.txt"]
    Client -->|target_link_libraries| Imported["SecureBrowser::shared<br/>trỏ tới prefix/lib/libsecure_browser.so.1.1.0"]
```

- `add_library(SecureBrowser::shared ALIAS secure_browser_shared)` tạo tên tiện dùng trong build tree. Khi cài, `EXPORT_NAME shared` kết hợp với `install(EXPORT ... NAMESPACE SecureBrowser::)` để tạo tên imported target `SecureBrowser::shared` trong package. Bản tĩnh dùng cùng cơ chế với tên `SecureBrowser::static`. [Alias và export](../secure-browser-sdk/CMakeLists.txt#L151)
- `install(TARGETS ... EXPORT SecureBrowserTargets)` gắn target vào tập export. `install(EXPORT SecureBrowserTargets ...)` cài file mô tả target và vị trí binary theo cấu hình. Với SDK Release, file `SecureBrowserTargets-release.cmake` chứa đường dẫn đến `.a`, `.so` và subprocess tương ứng. [Cài metadata target](../secure-browser-sdk/CMakeLists.txt#L165)
- `install(FILES ...)` cài các file như `libcef.so` hoặc tài liệu. `install(PROGRAMS ...)` cấp quyền thực thi mặc định cho `chrome-sandbox`. `install(DIRECTORY "${CEF_ROOT}/Resources/" ...)` chép nội dung bên trong `Resources/` vào thư mục đích vì đường dẫn nguồn có dấu `/` cuối. `DESTINATION` tương đối được tính từ prefix cài. [Quy tắc cài CEF](../secure-browser-sdk/CMakeLists.txt#L125)
- `configure_package_config_file(... PATH_VARS CMAKE_INSTALL_BINDIR)` biến template thành config đã cấu hình. `@PACKAGE_INIT@` bổ sung logic xác định prefix từ vị trí config. `@SB_BUILD_BROWSER@`, `@SB_BUNDLE_CEF@` và `@SB_EXTERNAL_CEF_ROOT@` nhận giá trị từ lần configure SDK. `set_and_check()` kiểm tra thư mục runtime trong package bundled. [Hàm sinh config](../secure-browser-sdk/CMakeLists.txt#L178) · [Template package](../secure-browser-sdk/cmake/SecureBrowserConfig.cmake.in#L2)
- Khi consumer gọi `find_package()`, config tìm `Threads`; với bản browser, config tìm thêm X11 và tạo imported target `SecureBrowser::cef` nếu target này chưa có. Config ưu tiên `libcef.so` trong `bin/` của package bundled. Với package browser bên ngoài, nó dùng `CEF_ROOT` do consumer chỉ định hoặc đường dẫn lưu lúc build. Sau đó config đọc `SecureBrowserTargets.cmake` để công bố các target SDK. [Nạp dependency và target đã cài](../secure-browser-sdk/cmake/SecureBrowserConfig.cmake.in#L13)
- `write_basic_package_version_file(... COMPATIBILITY SameMajorVersion)` sinh kiểm tra phiên bản. Vì Qt yêu cầu `1.1`, gói `1.1.0` đáp ứng yêu cầu và gói `1.0.0` thấp hơn phiên bản được yêu cầu. [Quy tắc version](../secure-browser-sdk/CMakeLists.txt#L184) · [Phiên bản Qt client yêu cầu](../secure-browser-client-qt/CMakeLists.txt#L11)

Với bố cục `lib/` và `bin/` thông thường, gói bundled cho `libsecure_browser.so` đường tìm thư viện lúc chạy `$ORIGIN/../bin`. `$ORIGIN` được loader hiểu là thư mục của binary chứa thiết lập đó. Subprocess dùng `$ORIGIN` để tìm CEF cạnh executable. Với package browser không bundle, `INSTALL_RPATH` của SDK trỏ đến `Release/` của CEF dùng lúc build. [Thiết lập RPATH và cài runtime](../secure-browser-sdk/CMakeLists.txt#L106)

```text
stage/secure-browser-sdk-browser-1.1.0-linux-x86_64/
├── include/secure_browser/
│   ├── secure_browser.h
│   ├── adblock.h
│   └── browser.h
├── lib/
│   ├── libsecure_browser_static.a
│   ├── libsecure_browser.so -> libsecure_browser.so.1 -> libsecure_browser.so.1.1.0
│   ├── libcef_dll_wrapper.a
│   └── cmake/SecureBrowser/
│       ├── SecureBrowserConfig.cmake
│       ├── SecureBrowserConfigVersion.cmake
│       ├── SecureBrowserTargets.cmake
│       └── SecureBrowserTargets-release.cmake
├── bin/
│   ├── secure_browser_subprocess
│   ├── libcef.so
│   ├── chrome-sandbox
│   └── resources CEF, gồm locales/
└── share/SecureBrowser/
    ├── cef/
    └── examples/bundled_client/
```

## 4. Cấu hình build Qt client

### 4.1. `CMakePresets.json`

JSON dùng cặp `"key": value` để khai báo cấu hình. `{}` bao object, `[]` bao danh sách. Trong file này, `"version": 3` là phiên bản định dạng preset. Nó độc lập với phiên bản SDK và yêu cầu CMake tối thiểu của project. [Preset của Qt client](../secure-browser-client-qt/CMakePresets.json)

| Trường trong preset | Giá trị và tác dụng |
| --- | --- |
| `configurePresets[].name` và `displayName` | ID `desktop` dùng với `cmake --preset desktop`. Tên hiển thị là `Desktop Qt 6`. |
| `generator` | `Ninja`, tương ứng với `-G Ninja` khi configure thủ công. |
| `binaryDir` | `${sourceDir}/build/desktop`. `${sourceDir}` là macro preset trỏ tới thư mục Qt client. |
| `cacheVariables` | Đặt `CMAKE_BUILD_TYPE=Debug` cho client và `CMAKE_PREFIX_PATH` tới SDK 1.1.0 trong `stage/`. |
| `buildPresets[].configurePreset` | Cho `cmake --build --preset desktop` dùng thư mục build do configure preset `desktop` xác định. |

Preset là cách lưu lệnh mặc định để terminal và Qt Creator dùng lại. Có thể configure trực tiếp bằng `cmake -S secure-browser-client-qt -B <build> -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=<prefix>`. `CMAKE_PREFIX_PATH` trỏ đến thư mục cài SDK. `SecureBrowser_DIR` là lựa chọn chỉ trực tiếp thư mục chứa `SecureBrowserConfig.cmake`. [Preset](../secure-browser-client-qt/CMakePresets.json) · [Lệnh configure thủ công](build-commands.md#2-build-qt-client)

### 4.2. `CMakeLists.txt` của Qt client

1. `find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)` tìm Qt 6 Widgets và cung cấp `Qt6::Widgets`. `find_package(SecureBrowser 1.1 CONFIG REQUIRED HINTS ...)` đọc config của SDK đã cài. `HINTS` cung cấp thêm đường dẫn tìm gói trong `stage/`. Cờ `SecureBrowser_WITH_BUNDLED_CEF` từ package config được kiểm tra ngay sau đó. [Tìm dependency Qt và SDK](../secure-browser-client-qt/CMakeLists.txt#L8)
2. `qt_add_executable(secure_browser_qt_client ...)` tạo target từ `main.cpp`, `mainwindow.cpp`, `mainwindow.h` và `mainwindow.ui`. `AUTOUIC ON` cho CMake gọi Qt UI Compiler khi thấy `#include "ui_mainwindow.h"`. Header được sinh trong `secure_browser_qt_client_autogen/include/` của build tree và được compiler dùng khi biên dịch `mainwindow.cpp`. [Khai báo executable](../secure-browser-client-qt/CMakeLists.txt#L19) · [Include header UIC](../secure-browser-client-qt/ui/mainwindow.cpp#L2)
3. `target_link_libraries(... PRIVATE Qt6::Widgets SecureBrowser::shared)` lấy include path và thông tin liên kết từ hai imported target. `RUNTIME_OUTPUT_DIRECTORY` đặt executable vào `<build>/bin/`. Với preset này, client Debug liên kết được với gói SDK đã build Release vì CMake lấy binary Release do imported target cung cấp. [Thuộc tính và link của target Qt](../secure-browser-client-qt/CMakeLists.txt#L26)
4. `target_compile_definitions(...)` đưa `SB_CLIENT_SUBPROCESS` và `SB_CLIENT_RUNTIME_DIR` vào executable dưới dạng đường dẫn chuỗi. `main.cpp` dùng chúng để tạo `sb_runtime_config_t`. Hai giá trị này đến từ package import. Nếu đổi vị trí gói đã cài, configure và build lại client để cập nhật các đường dẫn được nhúng. [Macro đường dẫn runtime](../secure-browser-client-qt/CMakeLists.txt#L37) · [Sử dụng trong main](../secure-browser-client-qt/ui/main.cpp#L68)

### 4.3. `cmake/ImportEasyList.cmake` và target dữ liệu

```mermaid
flowchart LR
    Cmake["Qt CMakeLists.txt"] -->|add_custom_command OUTPUT| Task["Ninja chạy cmake -P ImportEasyList.cmake"]
    Base["default-adblock.rules"] -->|EASYLIST_BASE_RULES| Task
    Offline["SB_EASYLIST_SOURCE<br/>file EasyList trên ổ đĩa"] -->|EASYLIST_INPUT nếu được chỉ định| Task
    Task -->|lọc, ghép và rename file tạm| Rules["build/desktop/bin/easylist.rules"]
    Rules -->|DEPENDS| DataTarget["Target easylist_rules"]
    DataTarget -->|add_dependencies| AppTarget["Target secure_browser_qt_client"]
    Update["Target update_easylist"] -->|chạy lại script| Task
    Rules -->|main.cpp mở khi chạy| Runtime["sb_adblock_load_rules"]
```

- `set(SB_EASYLIST_SOURCE "" CACHE FILEPATH ...)` khai báo đường dẫn tùy chọn cho EasyList trên ổ đĩa. Nếu bỏ trống, script tạo đầu ra chỉ từ `default-adblock.rules`. `set(easyListCommand ...)` gom lệnh CMake và các đối số `-DEASYLIST_INPUT=...`, `-DEASYLIST_OUTPUT=...`, `-DEASYLIST_BASE_RULES=...`. `cmake -P` chạy script CMake riêng ở bước build. [Tham số của script](../secure-browser-client-qt/CMakeLists.txt#L42)
- `add_custom_command(OUTPUT ... COMMAND ... DEPENDS ... VERBATIM)` khai báo cách sinh file và những đầu vào làm file cần được tạo lại. `VERBATIM` yêu cầu CMake xử lý quoting đối số cho công cụ build. `add_custom_target(easylist_rules DEPENDS ...)` đưa file vào đồ thị build. `add_dependencies(secure_browser_qt_client easylist_rules)` buộc target Qt kéo theo target rule. `update_easylist` là target gọi script chủ động mỗi khi yêu cầu build target đó. [Target tạo và cập nhật rule](../secure-browser-client-qt/CMakeLists.txt#L55)
- `function(reportImportFailure reason)` chọn cách xử lý khi file EasyList cục bộ đã cấu hình có dữ liệu không hợp lệ. Build mặc định truyền `EASYLIST_ALLOW_FALLBACK=ON`, nên script có thể ghi rule trong repo nếu chưa có đầu ra và báo cảnh báo. Target cập nhật báo lỗi nếu import thất bại, giữ file đã sinh lần trước. [Cách xử lý lỗi import](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-client-qt/cmake/ImportEasyList.cmake#L11)
- `file(STRINGS ... REGEX ...)` lấy các dòng khớp pattern từ file input. Cú pháp chuỗi ngoặc `[=[\^]=]` giữ nguyên dấu gạch chéo ngược để regex khớp ký tự `^`. `foreach(... IN LISTS ...)` duyệt danh sách, `CMAKE_MATCH_1` lấy nhóm capture đầu tiên và `DEFINED exceptionHost_${suffix}` kiểm tra biến đánh dấu ngoại lệ cho host đó. [Đọc và lọc EasyList](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-client-qt/cmake/ImportEasyList.cmake#L42)
- `file(WRITE ...)` tạo file tạm chứa rule mặc định. Khi nhập thêm EasyList, `file(APPEND ...)` thêm các dòng `block-domain` đã chuyển đổi. `file(RENAME ...)` đưa file hoàn chỉnh vào đường dẫn đầu ra. Qt mở file này lúc chạy, trừ khi người dùng truyền `--rules`. [Ghi kết quả import](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-client-qt/cmake/ImportEasyList.cmake#L77) · [Chọn file lúc chạy](../secure-browser-client-qt/ui/main.cpp#L55)

## 5. Script Bash và build client mẫu

### Script SDK

Hai script dùng `#!/usr/bin/env bash` để chạy bằng Bash. `set -euo pipefail` yêu cầu Bash dừng với lỗi lệnh đủ điều kiện, báo lỗi biến chưa gán và phát hiện lỗi trong pipeline. `$(...)` lấy stdout của lệnh. Biểu thức `$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)` xác định repo từ vị trí script. Quote quanh biến giữ đường dẫn thành một đối số, còn `--` kết thúc phần tùy chọn của lệnh. [Script build](../scripts/rebuild-sdk.sh) · [Script install](../scripts/install-sdk.sh)

| File | Cú pháp và đầu ra |
| --- | --- |
| `scripts/rebuild-sdk.sh` | `cmake -S ... -B ... -G Ninja` configure `build/sdk/` ở Release kèm CEF. Dấu `\` nối dòng trong lệnh Bash. `--clean-first` dọn output build rồi biên dịch. `"${CMAKE_BUILD_PARALLEL_LEVEL:-6}"` dùng giá trị biến nếu có và mặc định 6 khi biến chưa đặt hoặc rỗng. |
| `scripts/install-sdk.sh` | `[[ ... ]]` kiểm tra điều kiện Bash như `-f` cho file và `-x` cho quyền thực thi. `(( $# > 1 ))` kiểm tra số tham số. `sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p'` lấy version từ CMake cache để tạo prefix mặc định. `"${1:-...}"` chọn đối số thứ nhất hoặc prefix mặc định. |
| `scripts/install-sdk.sh` khi cài lại | `-L` nhận diện symlink, `-u` kiểm tra bit SUID. Nếu helper thuộc một trong hai trường hợp, script chuyển nó tạm sang thư mục do `mktemp -d` tạo. `trap restore_sandbox EXIT` đăng ký hàm khôi phục khi script thoát. `cmake --install ... --prefix ...` cài SDK, sau đó script khôi phục helper đã giữ. [Đoạn cài và khôi phục](../scripts/install-sdk.sh#L31) |

`install-sdk.sh` đọc build tree cố định `build/sdk/`, nên các lệnh build thủ công ở thư mục khác cần dùng `cmake --install <build-dir> --prefix <prefix>` cho đúng kết quả build. Bước `--clean-first` dọn sản phẩm do Ninja quản lý và giữ cấu hình cache của thư mục build. [Đường dẫn build của script](../scripts/rebuild-sdk.sh#L4) · [Kiểm tra đầu ra trước khi cài](../scripts/install-sdk.sh#L13)

### Ví dụ C, Rust và Python

| File | Cú pháp và kết quả |
| --- | --- |
| `secure-browser-sdk/examples/bundled_client/CMakeLists.txt` | `find_package(SecureBrowser 1 CONFIG REQUIRED)` tìm gói đã cài và kiểm tra gói bundled. `add_executable(browser_client main.c)` tạo executable, `target_compile_features(... c_std_11)` yêu cầu C11, `target_link_libraries(... SecureBrowser::shared)` liên kết SDK. Hai macro runtime được lấy giống Qt. [CMake ví dụ C](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/examples/bundled_client/CMakeLists.txt) |
| `demo/rust/Cargo.toml` | `[package]` mở bảng TOML chứa `name`, `version`, `edition`, phiên bản Rust tối thiểu `rust-version` và `publish = false`. Khi chạy Cargo, target mặc định lấy `src/main.rs`, tạo executable `secure-browser-rust-demo` trong `target/debug/` với profile dev. [Manifest Rust](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/demo/rust/Cargo.toml) |
| `demo/rust/Cargo.lock` | Cargo sinh file khóa. `version = 3` ở đầu là định dạng lockfile. `[[package]]` là một mục trong mảng bảng TOML. Hiện file chỉ ghi package demo vì demo dùng thư viện chuẩn Rust. [Lockfile](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/demo/rust/Cargo.lock) |
| `demo/rust/build.rs` | Cargo chạy build script trước khi link. `cargo:rerun-if-env-changed=...` theo dõi `SECURE_BROWSER_SDK_ROOT`. `cargo:rustc-link-search=native=...` đưa thư mục `lib/` ra linker, `cargo:rustc-link-lib=dylib=secure_browser` liên kết shared library và `cargo:rustc-link-arg=-Wl,-rpath,...` ghi đường tìm thư viện lúc chạy. [Build script Rust](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/demo/rust/build.rs) |
| `demo/python/main.py` | Python lấy SDK root từ môi trường hoặc `stage/`, rồi gọi `ctypes.CDLL(...)` với đường dẫn `lib/libsecure_browser.so`. Việc nạp diễn ra lúc chạy script. Demo này dùng thư viện chuẩn Python. [Điểm nạp SDK](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/demo/python/main.py) |

## 6. Liên kết và nạp thư viện lúc chạy

```mermaid
flowchart LR
    CPP["Qt .cpp + ui_mainwindow.h"] -->|compiler đọc header public| Objects["Object files .o"]
    Headers["Gói SDK: include/secure_browser/"] --> Objects
    Objects --> Link["Linker"]
    Qt["Qt6::Widgets"] --> Link
    SDK["SecureBrowser::shared<br/>libsecure_browser.so.1.1.0"] --> Link
    Cef["SecureBrowser::cef<br/>bin/libcef.so"] --> Link
    Link --> Exe["bin/secure_browser_qt_client<br/>ELF NEEDED + RUNPATH"]
    Exe --> Loader["Linux dynamic loader"]
    SDK --> Loader
    Cef --> Loader
    Loader --> Client["Qt main()"]
    Client -->|sb_runtime_config_t| Chromium["CEF runtime"]
    Chromium -->|mở tiến trình con khi cần| Helper["bin/secure_browser_subprocess"]
    Chromium --> Resources["bin/locales và resources CEF"]
    Client -->|đọc file khi chạy| Rules["bin/easylist.rules"]
```

- **Khi compile**, compiler đọc header public để biết kiểu và chữ ký C API. File `.o` chứa tham chiếu tới tên hàm SDK mà executable sẽ gọi.
- **Khi link**, `SecureBrowser::shared` cung cấp vị trí thư viện để linker giải quyết symbol. Trên Linux, executable đã kiểm tra có mục `NEEDED` cho `libsecure_browser.so.1` và `libcef.so`. `RUNPATH` của bản Qt build chứa `<prefix>/lib` và `<prefix>/bin` vì CMake biết vị trí các shared target đã import.
- **Khi chạy**, loader dùng các đường dẫn đã ghi để nạp thư viện từ package. Sau khi vào `main()`, client dùng đường dẫn subprocess và resources đã được CMake đưa vào macro. `SecureBrowserConfig.cmake` phục vụ bước configure. `easylist.rules` phục vụ bước chạy. Hai file này không được linker đưa vào executable. [Cấu hình link Qt](../secure-browser-client-qt/CMakeLists.txt#L34) · [Package config](../secure-browser-sdk/cmake/SecureBrowserConfig.cmake.in#L21) · [Khởi tạo runtime](../secure-browser-client-qt/ui/main.cpp#L52)

Có thể xem quan hệ giữa target và file bằng các lệnh sau sau khi build tại các thư mục mặc định.

```bash
ninja -C build/sdk -t targets all
ninja -C secure-browser-client-qt/build/desktop -t query bin/secure_browser_qt_client
readelf -d secure-browser-client-qt/build/desktop/bin/secure_browser_qt_client
```

## 7. Đối chiếu với build thực tế

| Phần kiểm tra | Kết quả |
| --- | --- |
| Root `CMakeLists.txt` với `SB_BUILD_BROWSER=OFF` | Configure, build Release và install thành công trong thư mục tạm. Có đủ `.a`, `.so`, hai header cơ sở và AdBlock, cùng bốn file CMake package của bản Release. Một client C độc lập tìm package bằng `find_package()`, link lần lượt với `SecureBrowser::static` và `SecureBrowser::shared`. Cả hai executable tạo được handle và in phiên bản `1.1.0`. |
| SDK browser với `SB_BUILD_BROWSER=ON` và `SB_BUNDLE_CEF=ON` | Configure thành công. Đồ thị Ninja có hai thư viện SDK, wrapper và subprocess. Sau khi khôi phục `CefAdapter::OnPaint()`, hai thư viện đã được build lại và cài vào `stage/`. Qt và ví dụ C đều link được với package vừa cài. [Kết quả kiểm tra hiện tại](task_status.md) |
| Qt client với preset `desktop` và package SDK có sẵn trong `stage/` | Build Debug và link thành công. Xác nhận có executable, `ui_mainwindow.h` và `easylist.rules`. Đã chạy target `update_easylist` bằng file đầu vào nội bộ và kiểm tra `NEEDED`, `RUNPATH` bằng `readelf`. |
| Ví dụ C, Python và script Bash | Ví dụ C build với gói trong `stage/`. Python gọi shared library của SDK core vừa cài và trả kết quả `BLOCK`. Hai script Bash qua kiểm tra cú pháp `bash -n`. |
| Runtime đồ họa và Rust | Phiên kiểm tra tập trung vào cấu hình và liên kết. Chưa chạy Chromium trên giao diện. Rust được đối chiếu theo manifest và build script, máy kiểm tra thiếu Cargo trong `PATH`. |
