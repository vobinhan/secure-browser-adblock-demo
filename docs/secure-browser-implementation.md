# Triển khai Secure Browser từ UI Qt 6 đến AdBlock

Hướng dẫn thực hành theo bốn giai đoạn. Build và test xong một giai đoạn rồi mới thêm phụ thuộc ở giai đoạn kế tiếp.

| Giai đoạn | Phần tự viết | Dấu hiệu đạt |
|---|---|---|
| [1. UI Qt 6](#giai-doan-1) | Cửa sổ, thanh công cụ, vùng hiển thị và signal/slot | Nhập địa chỉ và bấm nút cập nhật đúng UI |
| [2. CEF trong UI](#giai-doan-2) | Runtime CEF, cửa sổ con X11, message pump và đóng browser | Chromium render trang mẫu trong cửa sổ Qt và đóng đúng thứ tự |
| [3. SDK và AdBlock](#giai-doan-3) | C API, instance, URL, parser, matcher, snapshot và engine | SDK qua test tĩnh, động và đồng thời |
| [4. App giao tiếp với SDK](#giai-doan-4) | Lifecycle của handle, request adapter, nút điều khiển và thống kê | App dùng đúng SDK đã cài và smoke test cho bộ đếm `1 → 1 → 2` |

## Chuẩn bị

Hướng dẫn dùng Linux x86_64, GCC hỗ trợ C++20, CMake từ 3.24 và Qt 6 từ 6.2. App nhúng CEF theo đường X11, nên desktop Wayland cần XWayland. Xem danh sách dependency theo hệ điều hành trong [README](../README.md#L5).

Chạy từ **gốc repo hiện tại** để lấy đường dẫn. Giữ hai biến dưới đây cho các lệnh ở các giai đoạn sau.

```bash
REPO_ROOT="$(pwd -P)"
PRACTICE_ROOT="$(mktemp -d)"
mkdir -p "$PRACTICE_ROOT/qt-ui/src" "$PRACTICE_ROOT/cef-ui/src"

cc --version
c++ --version
cmake --version
ninja --version
```

Hai project ở giai đoạn 1 và 2 là mẫu thực hành độc lập. Giai đoạn 3 hướng dẫn dựng SDK riêng. Giai đoạn 4 build app hoàn chỉnh trong repo với package SDK đã cài. Dùng thư mục build khác nhau để CMake không dùng nhầm cache giữa các mốc.

<a name="giai-doan-1"></a>

## 1. Xây dựng UI bằng Qt 6

### 1.1. Chọn công cụ

Dùng **Qt Creator** để mở `CMakeLists.txt`, chọn kit Desktop có Qt 6, GCC và CMake. Ở giai đoạn này chỉ cần module **Qt Widgets**. Có thể build bằng terminal để kiểm tra độc lập với cấu hình IDE.

App hiện tại tạo UI trực tiếp bằng C++. Nếu muốn luyện kéo thả, dùng **Qt Widgets Designer** trong chế độ **Design** của Qt Creator. Chọn form **Main Window**, tạo toolbar, ô địa chỉ, nút AdBlock, nhãn đếm và một `QWidget` làm vùng chứa cho bước CEF. Thêm file `.ui` vào CMake, bật `CMAKE_AUTOUIC` trước khi tạo target, rồi gọi `setupUi()` trong constructor C++. Các event vẫn được nối bằng signal/slot. [Hướng dẫn công cụ và UI](build-secure-browser-app.md#L7)

### 1.2. Viết theo thứ tự

1. Tạo `QApplication` để có vòng lặp sự kiện.
2. Tạo `QMainWindow`, rồi thêm `QToolBar` làm thanh công cụ trên.
3. Đặt `QLineEdit`, nút AdBlock dạng checkable và nhãn đếm lên toolbar.
4. Đặt vùng hiển thị ở giữa bằng `setCentralWidget()`. Mốc này dùng `QLabel` để quan sát dữ liệu từ ô địa chỉ. Mốc sau thay bằng `QWidget` native.
5. Nối `returnPressed` và `toggled` với lambda. Lấy cửa sổ làm context để Qt quản lý vòng đời kết nối.
6. Gọi `show()` và chạy `app.exec()`. Các thao tác lên widget được thực hiện trên UI thread.

**`qt-ui/CMakeLists.txt`**

<!-- example: qt-ui/CMakeLists.txt -->

```cmake
cmake_minimum_required(VERSION 3.24)
project(QtUiCheckpoint LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
add_executable(qt_ui_checkpoint src/main.cpp)
target_compile_features(qt_ui_checkpoint PRIVATE cxx_std_20)
target_link_libraries(qt_ui_checkpoint PRIVATE Qt6::Widgets)
```

**`qt-ui/src/main.cpp`**

<!-- example: qt-ui/src/main.cpp -->

```cpp
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPushButton>
#include <QToolBar>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QMainWindow window;
    auto* toolbar = window.addToolBar("Navigation");

    auto* address = new QLineEdit;
    address->setPlaceholderText("Enter a URL");
    toolbar->addWidget(address);

    auto* toggle = new QPushButton("AdBlock on");
    toggle->setCheckable(true);
    toggle->setChecked(true);
    toolbar->addWidget(toggle);
    toolbar->addWidget(new QLabel("Blocked this session: 0"));

    auto* view = new QLabel("Browser view");
    window.setCentralWidget(view);

    QObject::connect(address, &QLineEdit::returnPressed, &window, [address, view] {
        view->setText(address->text().trimmed());
    });
    QObject::connect(toggle, &QPushButton::toggled, &window, [toggle](bool isEnabled) {
        toggle->setText(isEnabled ? "AdBlock on" : "AdBlock off");
    });

    if (app.arguments().contains("--check-ui")) {
        address->setText("  https://example.com/  ");
        const bool hasInvoked = QMetaObject::invokeMethod(address, "returnPressed");
        toggle->click();
        return hasInvoked && view->text() == "https://example.com/" &&
                       toggle->text() == "AdBlock off"
                   ? 0 : 1;
    }

    window.resize(1100, 740);
    window.show();
    return app.exec();
}
```

### 1.3. Build và test

```bash
cmake -S "$PRACTICE_ROOT/qt-ui" -B "$PRACTICE_ROOT/build-qt" -G Ninja
cmake --build "$PRACTICE_ROOT/build-qt" --parallel 4

QT_QPA_PLATFORM=offscreen "$PRACTICE_ROOT/build-qt/qt_ui_checkpoint" --check-ui
"$PRACTICE_ROOT/build-qt/qt_ui_checkpoint"
```

`--check-ui` phải thoát với mã 0. Khi chạy giao diện thật, nhập URL rồi nhấn Enter để thấy label đổi. Bấm nút AdBlock để thấy nhãn chuyển sang **AdBlock off**. Ở mốc này nút chỉ kiểm tra signal/slot. [BrowserWindow trong app hoàn chỉnh](../secure-browser-app/src/main.cpp#L45)

<a name="giai-doan-2"></a>

## 2. Nhúng CEF vào UI Qt

### 2.1. Chuẩn bị dependency và xác định thứ tự khởi động

Từ repo, lấy bản CEF đã chọn cho app. `CEF_ROOT` trỏ tới thư mục có `include/`, `cmake/`, `Release/libcef.so` và `Resources/`.

```bash
CEF_ROOT="$("$REPO_ROOT/scripts/fetch-cef-linux64.sh")"
test -f "$CEF_ROOT/Release/libcef.so"
```

Cần liên kết Qt Widgets để tạo UI, X11 để dùng native window, `libcef_dll_wrapper` để gọi API C++ của CEF và `libcef.so` để chạy Chromium. Các file `.pak`, ICU, locales và các tài nguyên runtime được đặt cạnh executable theo danh sách do CEF cung cấp. Hướng dẫn dùng bản Minimal và cấu hình Release như repo. [CMake app hiện tại](../secure-browser-app/CMakeLists.txt)

1. Viết `CefRuntime` để nhận `OnContextInitialized()`. Chọn Ozone X11 cho browser process để khớp với Qt `xcb`.
2. Viết `main()` gọi `CefExecuteProcess()` trước Qt. Nếu là tiến trình con, trả mã thoát. Tiến trình browser đi vào `runBrowser()`. Giữ annotation ở entry point như source hiện tại.
3. Trong `runBrowser()`, tạo `QApplication`, lấy X11 display, tạo profile tạm, khai báo đường dẫn runtime và gọi `CefInitialize()`.
4. Trong cửa sổ Qt, tạo một `QWidget` có `Qt::WA_NativeWindow`. Sau khi context sẵn sàng, dùng `winId()` trong `SetAsChild()` rồi gọi `CreateBrowserSync()`.
5. Dùng timer Qt 10 ms để gọi `CefDoMessageLoopWork()`. Khi vùng chứa resize, chỉnh kích thước cửa sổ con bằng `XResizeWindow()`. Dùng kích thước nhân `devicePixelRatioF()` để đổi từ kích thước logic của Qt sang pixel.
6. Nối callback `OnTitleChange()` về UI. Khi người dùng đóng cửa sổ, yêu cầu `CloseBrowser(true)`, chờ `OnBeforeClose()`, thoát Qt, rồi gọi `CefShutdown()`. [Khởi động và shutdown hiện tại](../secure-browser-app/src/main.cpp#L250)

### 2.2. CMake cho mốc CEF độc lập

**`cef-ui/CMakeLists.txt`**

<!-- example: cef-ui/CMakeLists.txt -->

```cmake
cmake_minimum_required(VERSION 3.24)
project(CefUiCheckpoint LANGUAGES C CXX)

set(CEF_ROOT "$ENV{CEF_ROOT}" CACHE PATH "Extracted CEF distribution")
if(NOT EXISTS "${CEF_ROOT}/cmake/FindCEF.cmake" OR
   NOT EXISTS "${CEF_ROOT}/Release/libcef.so")
    message(FATAL_ERROR "Set CEF_ROOT to the extracted CEF distribution")
endif()

list(PREPEND CMAKE_MODULE_PATH "${CEF_ROOT}/cmake")
set(CEF_TESTS_USE_X11 OFF)
find_package(CEF REQUIRED)
add_subdirectory("${CEF_LIBCEF_DLL_WRAPPER_PATH}" cef-wrapper)
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
find_package(X11 REQUIRED)

add_library(cef_runtime SHARED IMPORTED)
set_target_properties(cef_runtime PROPERTIES IMPORTED_LOCATION "${CEF_LIB_RELEASE}")
add_executable(cef_ui_checkpoint src/main.cpp)
target_compile_features(cef_ui_checkpoint PRIVATE cxx_std_20)
target_include_directories(cef_ui_checkpoint SYSTEM PRIVATE "${CEF_ROOT}")
target_link_libraries(cef_ui_checkpoint PRIVATE
    Qt6::Widgets X11::X11 libcef_dll_wrapper cef_runtime ${CEF_STANDARD_LIBS})
set_target_properties(cef_ui_checkpoint PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")

file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(asset IN LISTS CEF_BINARY_FILES CEF_RESOURCE_FILES)
    if(asset IN_LIST CEF_BINARY_FILES)
        set(source "${CEF_ROOT}/Release/${asset}")
    else()
        set(source "${CEF_ROOT}/Resources/${asset}")
    endif()
    file(CREATE_LINK "${source}" "${CMAKE_BINARY_DIR}/bin/${asset}" SYMBOLIC)
endforeach()
```

### 2.3. Mẫu CEF tối thiểu có kiểm tra callback

File dưới đây gom phần khởi động, client và cửa sổ vào một file cho dễ gõ và thử. Trong app hoàn chỉnh, các callback của `BrowserClient` nằm ở `cef_bridge.h/.cpp`. Trang mẫu là một `data:` URL để Chromium có thể render và tự báo kết quả ngay cả khi chưa có server.

**`cef-ui/src/main.cpp`**

<!-- example: cef-ui/src/main.cpp -->

```cpp
#include "include/base/cef_compiler_specific.h"
#include "include/cef_app.h"
#include "include/cef_client.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDebug>
#include <QDir>
#include <QGuiApplication>
#include <QMainWindow>
#include <QTemporaryDir>
#include <QTimer>
#include <QWidget>
#include <X11/Xlib.h>
#include <functional>
#include <string>

namespace {
constexpr char CHECK_TITLE[] = "CEF checkpoint";
constexpr char CHECK_URL[] =
    "data:text/html,%3Ctitle%3ECEF%20checkpoint%3C/title%3E"
    "%3Ch1%3EChromium%20inside%20Qt%3C/h1%3E";

class CefRuntime final : public CefApp, public CefBrowserProcessHandler {
public:
    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override {
        return this;
    }
    void OnContextInitialized() override { m_isReady = true; }
    void OnBeforeCommandLineProcessing(const CefString& processType,
                                       CefRefPtr<CefCommandLine> commandLine) override {
        if (processType.empty()) {
            commandLine->AppendSwitchWithValue("ozone-platform", "x11");
        }
    }

    bool m_isReady = false;

private:
    IMPLEMENT_REFCOUNTING(CefRuntime);
};

class BrowserClient final : public CefClient,
                            public CefLifeSpanHandler,
                            public CefDisplayHandler {
public:
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }

    void OnBeforeClose(CefRefPtr<CefBrowser>) override { m_onClosed(); }
    void OnTitleChange(CefRefPtr<CefBrowser>, const CefString& title) override {
        m_onTitleChange(title.ToString());
    }

    std::function<void()> m_onClosed;
    std::function<void(const std::string&)> m_onTitleChange;

private:
    IMPLEMENT_REFCOUNTING(BrowserClient);
};

class BrowserWindow final : public QMainWindow {
public:
    BrowserWindow(Display* display, bool isCheckMode)
        : m_display(display), m_isCheckMode(isCheckMode),
          m_client(new BrowserClient), m_exitCode(isCheckMode ? 1 : 0) {
        resize(1100, 740);
        setWindowTitle(QStringLiteral("Qt + CEF Checkpoint"));
        m_view->setAttribute(Qt::WA_NativeWindow);
        m_view->installEventFilter(this);
        setCentralWidget(m_view);

        m_client->m_onClosed = [this] {
            m_browser = nullptr;
            m_isClosing = true;
            QTimer::singleShot(0, this, [this] { close(); });
        };
        m_client->m_onTitleChange = [this](const std::string& title) {
            if (m_isCheckMode && !m_isClosing && title == CHECK_TITLE) {
                m_exitCode = 0;
                qInfo("PASS CEF rendered the page and reported its title");
                QTimer::singleShot(0, this, [this] { close(); });
            }
        };
    }

    void startBrowser() {
        CefWindowInfo windowInfo;
        windowInfo.SetAsChild(static_cast<CefWindowHandle>(m_view->winId()),
                              CefRect(0, 0, getPixelWidth(), getPixelHeight()));
        windowInfo.runtime_style = CEF_RUNTIME_STYLE_ALLOY;

        CefBrowserSettings settings;
        m_browser = CefBrowserHost::CreateBrowserSync(
            windowInfo, m_client, CHECK_URL, settings, nullptr, nullptr);
        if (!m_browser) {
            qCritical("CEF failed to create the browser");
            m_exitCode = 1;
            close();
        }
    }

protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        if (object == m_view && event->type() == QEvent::Resize &&
            m_browser && !m_isClosing) {
            const auto child = m_browser->GetHost()->GetWindowHandle();
            if (child) {
                XResizeWindow(m_display, child, getPixelWidth(), getPixelHeight());
                XFlush(m_display);
            }
        }
        return QMainWindow::eventFilter(object, event);
    }

    void closeEvent(QCloseEvent* event) override {
        if (!m_browser) {
            event->accept();
            QApplication::exit(m_exitCode);
            return;
        }
        event->ignore();
        if (!m_isClosing) {
            m_isClosing = true;
            m_browser->GetHost()->CloseBrowser(true);
        }
    }

private:
    int getPixelWidth() const {
        return qMax(1, qRound(m_view->width() * m_view->devicePixelRatioF()));
    }
    int getPixelHeight() const {
        return qMax(1, qRound(m_view->height() * m_view->devicePixelRatioF()));
    }

    Display* const m_display;
    const bool m_isCheckMode;
    CefRefPtr<BrowserClient> m_client;
    CefRefPtr<CefBrowser> m_browser;
    QWidget* const m_view = new QWidget;
    int m_exitCode;
    bool m_isClosing = false;
};

[[gnu::noinline]] int runBrowser(int argc, char** argv, const CefRefPtr<CefRuntime>& runtime) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "xcb");
    }
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    const bool isCheckMode = app.arguments().contains("--check-cef");

    auto* x11 = app.nativeInterface<QNativeInterface::QX11Application>();
    if (!x11 || !x11->display()) {
        qCritical("The Qt xcb platform and an X11 display are required");
        return 2;
    }

    QTemporaryDir profile(QDir::tempPath() + "/cef-ui-checkpoint-XXXXXX");
    if (!profile.isValid()) {
        return 1;
    }
    const auto directory = QApplication::applicationDirPath();
    CefSettings settings;
    settings.command_line_args_disabled = true;
    CefString(&settings.root_cache_path) = profile.path().toStdString();
    CefString(&settings.resources_dir_path) = directory.toStdString();
    CefString(&settings.locales_dir_path) = (directory + "/locales").toStdString();
    if (!CefInitialize(CefMainArgs(argc, argv), settings, runtime, nullptr)) {
        return CefGetExitCode();
    }

    int result;
    {
        BrowserWindow window(x11->display(), isCheckMode);
        QTimer pump;
        bool hasStarted = false;
        QObject::connect(&pump, &QTimer::timeout, &window, [&] {
            CefDoMessageLoopWork();
            if (runtime->m_isReady && !hasStarted) {
                hasStarted = true;
                window.show();
                window.startBrowser();
            }
        });
        if (isCheckMode) {
            QTimer::singleShot(20000, &window, [&window] { window.close(); });
        }
        pump.start(10);
        result = app.exec();
    }
    CefShutdown();
    return result;
}
}

NO_STACK_PROTECTOR int main(int argc, char** argv) {
    CefRefPtr<CefRuntime> runtime = new CefRuntime;
    const int childResult = CefExecuteProcess(CefMainArgs(argc, argv), runtime, nullptr);
    if (childResult >= 0) {
        return childResult;
    }
    return runBrowser(argc, argv, runtime);
}
```

### 2.4. Build và test

```bash
cmake -S "$PRACTICE_ROOT/cef-ui" -B "$PRACTICE_ROOT/build-cef" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCEF_ROOT="$CEF_ROOT"
cmake --build "$PRACTICE_ROOT/build-cef" --parallel 4

xvfb-run -a "$PRACTICE_ROOT/build-cef/bin/cef_ui_checkpoint" --check-cef
"$PRACTICE_ROOT/build-cef/bin/cef_ui_checkpoint"
```

Mốc này đạt khi chế độ `--check-cef` in `PASS CEF rendered the page and reported its title` và thoát 0. Khi mở thủ công, bạn sẽ thấy dòng **Chromium inside Qt**. Hãy thử resize và đóng cửa sổ để kiểm tra app thoát. Nếu build qua mà Chromium chưa hiển thị, kiểm tra phiên X11/XWayland, Qt `xcb` và các file runtime cạnh executable.

Với app hoàn chỉnh, giữ toolbar ở giai đoạn 1, thay vùng trung tâm bằng widget native. Nối Enter với `GetMainFrame()->LoadURL()`, Back/Forward với `GoBack()/GoForward()` khi khả dụng và Reload với `ReloadIgnoreCache()`. Dùng `OnAddressChange()` để cập nhật ô URL của main frame và `OnLoadError()` để hiện lỗi. Test lần lượt với hai URL và một địa chỉ loopback chưa có server. [Luồng điều hướng](build-secure-browser-app.md#L101)

<a name="giai-doan-3"></a>

## 3. Xây dựng Secure Browser SDK và AdBlock

SDK cần build độc lập để bạn có thể tìm lỗi trong matcher mà chưa cần mở trình duyệt. Dùng C++17 cho phần triển khai và C cho public API. [Hướng dẫn tự gõ đầy đủ từng file SDK](build-secure-browser-sdk.md)

### 3.1. Xây từng thành phần theo thứ tự phụ thuộc

| Thứ tự | File cần viết | Tại sao cần phần này? |
|---|---|---|
| 1 | `include/secure_browser/secure_browser.h`, `src/sdk_instance.h`, `src/api/sdk_api.cpp` | Có giao diện tạo/hủy instance từ C, rồi kiểm tra vòng đời riêng trước khi thêm policy. |
| 2 | `include/secure_browser/adblock.h`, `src/adblock/url.h/.cpp` | Định nghĩa request, quyết định và thống kê. Dùng một bộ hàm chuẩn hóa URL chung cho cả parser và matcher. |
| 3 | `src/adblock/rules.h`, `rule_parser.cpp`, `rule_matcher.cpp` | Parse file một lần khi nạp, tra rule trong bộ nhớ khi request đến và đổi bộ rule bằng snapshot. |
| 4 | `src/adblock/engine.h/.cpp` và `src/api/adblock_api.cpp` | Engine điều phối bật/tắt, parser, matcher và bộ đếm. C API kiểm tra tham số trước khi gọi engine. |
| 5 | `tests/adblock_test.c`, `tests/concurrency_test.cpp` | Kiểm tra hợp đồng C API qua thư viện tĩnh và động, rồi kiểm tra reload đồng thời với đánh giá request. |
| 6 | `CMakeLists.txt` và `cmake/SecureBrowserConfig.cmake.in` | Cài thư viện, public headers và CMake targets để app tìm được package độc lập. |

Nếu làm lại từ số 0, hãy dừng ở từng mốc trong hướng dẫn SDK để test. Các mốc có mã hoàn chỉnh cho [vòng đời](build-secure-browser-sdk.md#moc-1), [URL](build-secure-browser-sdk.md#moc-2), [rule parser và matcher](build-secure-browser-sdk.md#moc-3), [engine và C API](build-secure-browser-sdk.md#moc-4), [kiểm thử](build-secure-browser-sdk.md#moc-5) và [đóng gói](build-secure-browser-sdk.md#moc-6).

### 3.2. AdBlock hoạt động ra sao?

1. **Nạp rule.** `sb_adblock_load_rules()` gọi engine, engine gọi parser. Parser kiểm tra cả file rồi tạo `RuleSet` với ba tập gồm domain chặn, domain ngoại lệ và URL ngoại lệ. Nếu thành công, engine công bố snapshot mới bằng `RuleStore::publishSnapshot()`. Nếu có dòng sai, bộ rule đang dùng tiếp tục có hiệu lực.
2. **Đánh giá request.** `sb_adblock_check_request()` gọi engine với một request. Khi AdBlock tắt, engine trả `ALLOW`. Khi bật, engine lấy snapshot, chuẩn hóa URL rồi xét **ngoại lệ URL → ngoại lệ domain → domain chặn → mặc định cho phép**. Mỗi lần đánh giá thành công tăng đúng một bộ đếm.

Dùng hai rule sau để kiểm tra mức ưu tiên.

```text
block-domain 127.0.0.2
allow-url http://127.0.0.2:8765/essential.js
```

| Request | Kết quả khi bật | Lý do |
|---|---|---|
| `http://127.0.0.1:8765/content.js` | `ALLOW` | Host không khớp rule chặn. |
| `http://127.0.0.2:8765/banner.js` | `BLOCK` | Host khớp domain chặn. |
| `http://127.0.0.2:8765/essential.js` | `ALLOW` | Ngoại lệ URL có ưu tiên cao hơn. |

Dùng chung hàm chuẩn hóa để URL ngoại lệ trong file và URL request được so khớp cùng cách. Matcher xét hostname hoặc hậu tố theo ranh giới dấu chấm. Ví dụ `cdn.ads.example.test` có thể khớp `ads.example.test`, còn `notads.example.test` có nhãn khác. API hiện nhận cả nguồn và loại tài nguyên, nhưng matcher của demo dùng URL đích để xét rule. [Cách chuẩn hóa](../secure-browser-sdk/src/adblock/url.cpp) · [Thứ tự trong matcher](../secure-browser-sdk/src/adblock/rule_matcher.cpp#L22)

### 3.3. Public API C và quản lý instance

Đặt hai header công khai trong `include/secure_browser/`. Chúng dùng kiểu tương thích C. Bọc khai báo trong `extern "C"` khi compiler đang biên dịch C++, và dùng `SB_API` để xuất symbol của thư viện động. SDK giữ định nghĩa đầy đủ của `sb_sdk` trong `src/sdk_instance.h`. Caller dùng handle trỏ tới instance.

```c
typedef struct sb_sdk sb_sdk_t;

SB_API sb_status_t sb_sdk_create(const sb_sdk_config_t* config, sb_sdk_t** sdk);
SB_API void sb_sdk_destroy(sb_sdk_t* sdk);
SB_API sb_status_t sb_adblock_check_request(
    sb_sdk_t* sdk, const sb_request_t* request, sb_decision_t* decision);
```

`sb_sdk_create()` nhận `&handle` vì cần ghi con trỏ mới vào biến của caller. Với AdBlock, status báo lời gọi SDK thành công hay lỗi, còn `decision` báo `ALLOW` hay `BLOCK`. Wrapper C API kiểm tra đầu vào, gọi engine và chuyển exception thành mã lỗi. Module AdBlock được sở hữu trực tiếp bởi instance nên có thể thêm các tính năng khác theo composition. [Header vòng đời](../secure-browser-sdk/include/secure_browser/secure_browser.h) · [Header AdBlock](../secure-browser-sdk/include/secure_browser/adblock.h) · [Wrapper C API](../secure-browser-sdk/src/api/adblock_api.cpp)

### 3.4. Build, test và cài SDK

Dùng source trong repo để kiểm tra nhanh. Nếu bạn đã tự viết theo hướng dẫn SDK, đặt `SDK_SOURCE` trỏ tới thư mục thực hành tương ứng.

```bash
SDK_SOURCE="$REPO_ROOT/secure-browser-sdk"
SDK_STAGE="$PRACTICE_ROOT/stage"

cmake -S "$SDK_SOURCE" -B "$PRACTICE_ROOT/build-sdk" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release
cmake --build "$PRACTICE_ROOT/build-sdk" --parallel 4
ctest --test-dir "$PRACTICE_ROOT/build-sdk" --output-on-failure
cmake --install "$PRACTICE_ROOT/build-sdk" --prefix "$SDK_STAGE"

nm -D --defined-only "$PRACTICE_ROOT/build-sdk/libsecure_browser.so" | grep ' sb_'
```

Mốc này đạt khi `sdk_static`, `sdk_shared` và `sdk_concurrency` đều qua. Bản build cung cấp hai thư viện với bảy hàm C công khai, cùng package CMake trong `stage`. Để kiểm tra package bằng chương trình C riêng trước khi dùng Qt/CEF, làm phần consumer ở [mốc đóng gói SDK](build-secure-browser-sdk.md#moc-6).

<a name="giai-doan-4"></a>

## 4. Kết nối app và SDK sau khi cả hai chạy độc lập

### 4.1. Liên kết đúng package

Trong CMake của app, khi build độc lập, dùng `find_package(SecureBrowser 1 CONFIG REQUIRED)` và liên kết `SecureBrowser::static`. `CMAKE_PREFIX_PATH` phải trỏ tới `SDK_STAGE` ở giai đoạn 3. Target export cung cấp đường dẫn public headers, nên app include `secure_browser/adblock.h` qua target. [CMake app](../secure-browser-app/CMakeLists.txt)

### 4.2. App sở hữu handle và nạp rule lúc khởi động

Trong `runBrowser()`, tạo SDK sau khi lấy display X11 và trước `CefInitialize()`. Dùng `unique_ptr` trong scope bao quanh vòng lặp CEF để giữ handle còn hiệu lực.

```cpp
sb_sdk_t* handle = nullptr;
if (sb_sdk_create(nullptr, &handle) != SB_OK) {
    return 1;
}
std::unique_ptr<sb_sdk_t, decltype(&sb_sdk_destroy)> sdk(handle, sb_sdk_destroy);
```

Chọn file từ `--rules` hoặc `adblock.rules` cạnh executable. Gọi `sb_adblock_load_rules(sdk.get(), path, &lineError)` và kiểm tra status trước khi tạo browser. Truyền `sdk.get()` vào `BrowserWindow`, rồi tới `BrowserClient` và `RequestBridge`. Các đối tượng này mượn handle. Khi tắt app, đóng browser, chờ callback `OnBeforeClose()`, gọi `CefShutdown()`, rồi mới để owner hủy SDK. [Owner và đường dẫn rule trong app](../secure-browser-app/src/main.cpp#L272) · [Shutdown](../secure-browser-app/src/main.cpp#L323)

### 4.3. CEF gửi request sang SDK

Viết `GetResourceRequestHandler()` để tạo `RequestBridge` cho request. CEF gọi `OnBeforeResourceLoad()` trên IO thread.

1. Lấy URL và loại tài nguyên từ CEF. Chuyển loại CEF sang `sb_resource_type_t` và truyền nguồn khởi phát nếu có.
2. Dựng `sb_request_t` và gọi `sb_adblock_check_request()`. Giữ chuỗi URL sống cho tới khi lời gọi kết thúc.
3. Nếu SDK trả `SB_OK` và `BLOCK`, hủy tài nguyên hoặc iframe bằng `RV_CANCEL`. Với trang chính, dùng `GetResourceHandler()` trả 403 nội bộ để người dùng thấy thông báo chặn thay cho nội dung cũ.
4. Nếu SDK cho phép hoặc báo lỗi, trả `RV_CONTINUE`. Terminal có thể hiển thị `domain ALLOWED` hoặc `domain BLOCKED` để đối chiếu quyết định. [RequestBridge](../secure-browser-app/src/cef_request_adapter.cpp#L31)

### 4.4. UI gửi lệnh và đọc thống kê

| Sự kiện | Luồng gọi |
|---|---|
| Bấm **AdBlock on/off** | Qt phát `toggled` → app gọi `sb_adblock_set_enabled()` → đổi nhãn → reload. |
| Bấm **Load rules** | App mở hộp thoại → gọi `sb_adblock_load_rules()` → reload nếu thành công hoặc báo lỗi nếu thất bại. |
| Cập nhật **Blocked this session** | Timer trên UI thread mỗi 200 ms → `sb_adblock_get_stats()` → đổi nội dung nhãn. |

Bộ đếm được đọc ở UI thread. Callback CEF xử lý request trên IO thread và dùng snapshot cùng các bộ đếm atomic trong SDK. Cách này cho phép UI đổi rule trong lúc Chromium đang tải trang. [Nút điều khiển và timer](../secure-browser-app/src/main.cpp#L100) · [Sơ đồ request adapter](architecture/app/request-filtering.puml)

### 4.5. Build và test từ app hoàn chỉnh

```bash
cmake -S "$REPO_ROOT/secure-browser-app" -B "$PRACTICE_ROOT/build-app" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCEF_ROOT="$CEF_ROOT" \
  -DCMAKE_PREFIX_PATH="$SDK_STAGE"
cmake --build "$PRACTICE_ROOT/build-app" --parallel 4
grep '^SecureBrowser_DIR:' "$PRACTICE_ROOT/build-app/CMakeCache.txt"
```

Đường dẫn in ra phải nằm trong `SDK_STAGE`. Đây là cách kiểm tra CMake đã chọn package SDK vừa cài.

Khi chạy như trình duyệt bình thường, dùng `--url` để chọn trang HTTP(S) mở đầu. Python được dùng cho trang fixture và smoke test ở phần kế tiếp.

```bash
"$PRACTICE_ROOT/build-app/bin/secure_browser_demo" --url https://example.com/
```

Trước khi chạy smoke test, dừng server demo thủ công nếu nó đang giữ cổng 8765. Smoke test tự bật fixture và mở CEF trong Xvfb.

```bash
xvfb-run -a python3 "$REPO_ROOT/secure-browser-app/demo/smoke_test.py" \
  "$PRACTICE_ROOT/build-app/bin/secure_browser_demo"
```

| Pha | Banner | Script nội dung và ngoại lệ | Số lượt chặn |
|---|---|---|---|
| Bật | Bị chặn | Tải | 1 |
| Tắt | Tải | Tải | 1 |
| Bật lại | Bị chặn | Tải | 2 |

Smoke test đạt khi có ba dòng `PASS` và chương trình thoát 0. Khi thử thủ công với fixture đang chạy, mở `http://127.0.0.2:8765/banner.js` như URL trang chính để kiểm tra màn hình **Page blocked by AdBlock**, rồi tắt AdBlock để mở lại URL. [Smoke test Chromium](../secure-browser-app/demo/smoke_test.py) · [HLD tổng quan](architecture/overview-hld.pu)
