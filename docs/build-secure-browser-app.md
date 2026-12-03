# Xây dựng `secure-browser-app` từ đầu

Thứ tự mình đề xuất là **Qt Widgets → nhúng Chromium qua CEF → điều hướng → tích hợp SDK → chặn request → nối các nút AdBlock → kiểm tra trên UI**. Ở mỗi mốc, hãy build và xác nhận phần vừa thêm trước khi chuyển sang bước kế tiếp. Như vậy, nếu cửa sổ không hiển thị trang, bạn có thể khoanh vùng ở Qt/X11 hoặc CEF trước khi đưa SDK vào.

Hướng dẫn này là lộ trình dựng lại app theo source hiện tại trên **Linux x86_64 với X11 hoặc XWayland**. Mẫu Qt tối thiểu bên dưới đã build thành công. Cả **3 bài CTest của SDK** đều qua.

## 0. Chọn công cụ để xây dựng UI Qt 6

| Công cụ | Dùng để làm gì |
|---|---|
| **Qt Creator** | Viết C++, mở project CMake, build, chạy và debug. |
| **Qt Widgets** | Tạo `QMainWindow`, thanh công cụ, ô URL, nút AdBlock và vùng chứa Chromium. |
| **Qt Widgets Designer** | Kéo thả widget và lưu bố cục thành file `.ui`. Qt Creator mở file này trong chế độ **Design**. |
| **CMake + Ninja + GCC** | Cấu hình project, biên dịch và liên kết Qt, CEF và SDK. |

App dùng form **Main Window** của Qt Widgets Designer. File `.ui` khai báo bố cục và widget. `MainWindow` gọi `setupUi()`, nối signal/slot và chuyển native handle từ `browserView` cho `BrowserSession`. CMake bật `AUTOUIC` và `AUTOMOC` cho target app để sinh mã Qt trong thư mục build. [Form giao diện](../secure-browser-app/ui/mainwindow.ui) · [Lớp cửa sổ](../secure-browser-app/ui/mainwindow.cpp) · [CMake của app](../secure-browser-app/CMakeLists.txt)

```text
secure-browser-app/
├── CMakeLists.txt
├── cmake/
│   └── cef.cmake
├── ui/
│   ├── CMakeLists.txt
│   ├── main.cpp
│   ├── mainwindow.h
│   ├── mainwindow.cpp
│   └── mainwindow.ui
└── cef/
    ├── browser/browser_session.h/.cpp
    ├── runtime/cef_runtime.h/.cpp
    ├── client/browser_client.h/.cpp
    ├── integration/cef_request_adapter.h/.cpp
    └── sdk/
        ├── session.h/.cpp
        └── adblock/
            ├── adblock.h/.cpp
            └── adblock.rules
```

`ui/` theo bố cục project Qt Widgets của Qt Creator. CMake của App gọi `add_subdirectory(ui)` để đưa điểm vào, form và mã Qt vào target `secure_browser_demo`. CMake khai báo các nhóm **Header Files**, **Source Files**, **Forms** và **CMake Modules** cho IDE. [CMake của UI](../secure-browser-app/ui/CMakeLists.txt) · [Cấu hình nhóm file](../secure-browser-app/CMakeLists.txt) · [Module CEF](../secure-browser-app/cmake/cef.cmake)

**Cách mở repo hiện tại bằng Qt Creator:**

1. Mở `CMakeLists.txt` ở **thư mục gốc** repo.
2. Chọn kit **Desktop** có Qt 6, GCC và CMake. Dùng Ninja làm generator nếu tạo cấu hình mới.
3. Chọn cấu hình **Release**. Trong cấu hình CMake, đặt `SB_BUILD_APP=ON` và `CEF_ROOT` bằng đường dẫn tuyệt đối tới thư mục CEF đã giải nén.
4. Mở `secure-browser-app/ui/mainwindow.ui` trong cây project để chỉnh bố cục ở chế độ **Design**. Giữ widget `browserView` làm vùng nhúng Chromium.
5. Chọn target chạy **`secure_browser_demo`**. Có thể nhập `--url` hoặc `--rules` trong phần **Run Settings**. [Chuẩn bị CEF và môi trường](../README.md#L5)

Để chỉ mở App trong Qt Creator, chạy `./scripts/build.sh sdk` từ gốc repo, rồi mở `secure-browser-app/CMakeLists.txt`. Đặt `CMAKE_PREFIX_PATH` trỏ tới đường dẫn tuyệt đối của `build/sdk-install/` và đặt `CEF_ROOT` như trên.

## 1. Dựng cửa sổ Qt tối thiểu

Làm mốc này trong một thư mục thực hành riêng với hai file `CMakeLists.txt` và `src/main.cpp`. Mục tiêu là có một cửa sổ, một ô URL và một sự kiện Enter.

**`CMakeLists.txt`**

```cmake
cmake_minimum_required(VERSION 3.24)
project(SecureBrowserApp LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)

add_executable(secure_browser_demo src/main.cpp)
target_compile_features(secure_browser_demo PRIVATE cxx_std_20)
target_link_libraries(secure_browser_demo PRIVATE Qt6::Widgets)

set_target_properties(secure_browser_demo PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
```

**`src/main.cpp`**

```cpp
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QToolBar>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QMainWindow window;

    auto* toolbar = window.addToolBar("Navigation");
    auto* address = new QLineEdit;
    address->setPlaceholderText("Enter a URL");
    toolbar->addWidget(address);

    auto* view = new QLabel("Browser view");
    window.setCentralWidget(view);

    QObject::connect(address, &QLineEdit::returnPressed,
                     &window, [address, view] {
        view->setText(address->text().trimmed());
    });

    window.resize(1100, 740);
    window.show();
    return app.exec();
}
```

**Build và test từ thư mục thực hành:**

```bash
cmake -S . -B build-qt -G Ninja
cmake --build build-qt --parallel 4
./build-qt/bin/secure_browser_demo
```

**Kết quả cần thấy:** cửa sổ mở, nhập URL rồi nhấn Enter thì nội dung hiện trong label. Mốc này xác nhận Qt, CMake và kết nối signal/slot hoạt động. [Build Qt Widgets với CMake](https://doc.qt.io/qt-6/cmake-get-started.html)

Nếu dùng **Designer**, tạo form kiểu **Main Window**, thêm các control như ô URL, nút AdBlock và nhãn bộ đếm. Chừa một `QWidget` làm vùng chứa Chromium. Thêm `mainwindow.ui` vào target CMake và bật `CMAKE_AUTOUIC` trước khi tạo target. Trong C++, gọi `setupUi()` rồi viết các kết nối signal/slot. Bố cục có thể được tạo bằng Designer, còn `SetAsChild()` và các callback CEF vẫn được xử lý trong C++. [Thiết kế UI Widgets](https://doc.qt.io/qtcreator/creator-using-qt-designer.html) · [Tích hợp file `.ui` vào CMake](https://doc.qt.io/qt-6/cmake-get-started.html)

## 2. Tích hợp CEF và hiển thị một trang

Làm phần này **trước khi thêm AdBlock**. Giữ cửa sổ Qt ở bước 1, nhưng thay `QLabel` trung tâm bằng một `QWidget` native để làm cha cho cửa sổ Chromium.

1. **Chuẩn bị CEF.** Từ repo hiện tại, lấy đường dẫn bằng `CEF_ROOT="$(./scripts/fetch-cef-linux64.sh)"`. Bổ sung `find_package(CEF)`, `find_package(X11)`, `libcef_dll_wrapper` và `libcef.so` vào CMake. Dùng phần tạo symlink runtime trong CMake hiện tại để có `.pak`, locales và các tài nguyên CEF cạnh executable. [Script tải CEF](../scripts/fetch-cef-linux64.sh) · [CMake app](../secure-browser-app/CMakeLists.txt)
2. **Tách `main()` và `runBrowser()`.** Gọi `CefExecuteProcess()` trong `main()` trước khi tạo `QApplication`. Tiến trình con trả mã thoát tại đây. Tiến trình chính bước vào `runBrowser()`. Khi dựng lại trên Linux theo repo, giữ cấu trúc điểm vào hiện tại với `NO_STACK_PROTECTOR` ở `main()`. [Điểm vào hiện tại](../secure-browser-app/ui/main.cpp#L98) · [Ghi chú tương thích CEF trên Linux](https://github.com/chromiumembedded/cef/issues/3912)
3. **Khởi tạo CEF và bơm message loop.** Tạo profile tạm, gọi `CefInitialize()` và dùng `QTimer` gọi `CefDoMessageLoopWork()` mỗi 10 ms. `CefRuntime::OnContextInitialized()` báo thời điểm có thể bắt đầu tạo browser. [Luồng khởi tạo](../secure-browser-app/ui/main.cpp#L57)
4. **Nhúng browser.** Đặt `Qt::WA_NativeWindow` trên widget chứa trang. `MainWindow` truyền `winId()` và kích thước theo pixel sang `BrowserSession`. Session gọi `CefWindowInfo::SetAsChild()`, `CreateBrowserSync()` và xử lý resize bằng X11. [Nhúng và resize Chromium](../secure-browser-app/cef/browser/browser_session.cpp#L25)
5. **Triển khai đóng browser ngay ở mốc này.** `closeEvent()` gọi `BrowserSession::requestClose()`. Session yêu cầu `CloseBrowser(true)` và giải phóng tham chiếu browser khi nhận `OnBeforeClose()`. Sau đó Qt đóng cửa sổ, kết thúc event loop và App gọi `CefShutdown()`. [Đóng cửa sổ](../secure-browser-app/ui/mainwindow.cpp#L100)

**Build và test:** sau khi bổ sung các dependency CEF vào CMake của project thực hành, cấu hình bằng `cmake -S . -B build-cef -G Ninja -DCMAKE_BUILD_TYPE=Release -DCEF_ROOT="$CEF_ROOT"` rồi chạy `cmake --build build-cef --parallel 4`. Mở một trang HTML loopback đơn giản. Kiểm tra trang nằm **trong cửa sổ Qt**, vùng web đổi kích thước khi kéo cửa sổ và đóng cửa sổ thì tiến trình kết thúc.

## 3. Thêm điều hướng và đồng bộ thanh địa chỉ

Đặt khai báo `BrowserClient` trong `cef/client/browser_client.h` và phần triển khai trong `cef/client/browser_client.cpp`. `MainWindow` xử lý widget và sự kiện nút bấm. `BrowserSession` nhận lệnh điều hướng từ cửa sổ, gọi Chromium và nối callback của `BrowserClient` trở lại UI.

| Phần cần viết | Cách kiểm tra sau khi build |
|---|---|
| Enter trong ô URL → chuẩn hóa URL → `BrowserSession::navigate()` | Nhập một URL HTTP(S) hợp lệ và xác nhận trang tải. Nhập chuỗi sai rồi kiểm tra thông báo. |
| `OnAddressChange()` → cập nhật ô URL cho main frame | Bấm link trong trang và xem thanh địa chỉ đổi theo. |
| Back, Forward, Reload → các hàm tương ứng của `CefBrowser` | Mở hai trang rồi thử lần lượt ba nút. |
| `OnLoadError()` → đưa thông báo lên UI | Mở một cổng loopback không có server và kiểm tra trạng thái lỗi. |

Build lại ở mỗi thay đổi với `cmake --build build-cef --parallel 4`. [Callback điều hướng](../secure-browser-app/cef/client/browser_client.cpp) · [Điều hướng từ UI](../secure-browser-app/ui/mainwindow.cpp#L20)

## 4. Nối app với SDK, sau đó mới chặn request

**Đầu tiên, nối vòng đời và cấu hình SDK.** Thêm `SecureBrowser::static` vào target. Trong `runBrowser()`, tạo `sdk::Session` rồi dùng `sdk::AdBlock` để nạp rule trước khi khởi tạo CEF. Session gọi `sb_sdk_create()`, sở hữu handle bằng `unique_ptr` với deleter gọi `sb_sdk_destroy()` và sống đến sau `CefShutdown()`. [Vòng đời trong App](../secure-browser-app/ui/main.cpp#L42) · [SDK session](../secure-browser-app/cef/sdk/session.cpp)

**Sau đó, viết adapter trong `cef/integration/cef_request_adapter.cpp`:**

1. `BrowserClient::GetResourceRequestHandler()` gọi `createRequestHandler()` để lấy `RequestBridge` cho request.
2. Trong `OnBeforeResourceLoad()`, lấy URL, nguồn khởi phát và loại tài nguyên. Truyền chúng vào `sdk::AdBlock::isRequestBlocked()`.
3. Trong `cef/sdk/adblock/adblock.cpp`, dựng `sb_request_t` và gọi `sb_adblock_check_request()`. Callback CEF trả `RV_CANCEL` cho tài nguyên bị chặn hoặc trả trang **403 nội bộ** cho trang chính bị chặn. Request được phép hoặc gặp lỗi SDK thì tiếp tục.
4. In `domain ALLOWED` hoặc `domain BLOCKED` để đối chiếu kết quả ngay trên terminal. [Adapter hiện tại](../secure-browser-app/cef/integration/cef_request_adapter.cpp#L33)

**Từ mốc này, có thể dùng lệnh build đầy đủ của repo để kiểm tra cả app và SDK.** Chạy từ thư mục gốc:

```bash
CEF_ROOT="$(./scripts/fetch-cef-linux64.sh)"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_APP=ON -DCEF_ROOT="$CEF_ROOT"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

Kiểm tra SDK qua CTest trước. Sau đó mở app với `./build/bin/secure_browser_demo`. Nhập một URL HTTP(S) được phép, rồi thử một URL có hostname trong bộ rule chặn. Với trang bị chặn, kiểm tra màn hình **Page blocked by AdBlock** và log `domain BLOCKED`.

## 5. Nối điều khiển AdBlock vào UI

Thêm từng control và kiểm tra ngay sau khi nối signal:

| Control | Code cần nối | Test sau khi build |
|---|---|---|
| **AdBlock on/off** | `QPushButton::toggled` → `sdk::AdBlock::setEnabled()` → cập nhật nhãn → reload. | Tắt thì trang bị chặn được tải lại. Bật thì trang bị chặn lần nữa. |
| **Load rules** | `QFileDialog` → `sdk::AdBlock::loadRules()` → reload khi thành công hoặc hiện lỗi khi file sai. | Nạp file hợp lệ rồi thử file có một dòng sai. UI báo lỗi và bộ rule trước đó tiếp tục hoạt động. |
| **Blocked this session** | `QTimer` 200 ms → `sdk::AdBlock::getBlockedCount()` → cập nhật `QLabel`. | Mở một URL khớp rule. Kiểm tra bộ đếm tăng khi chặn request và giữ nguyên khi AdBlock tắt. |

Phần này nằm trong constructor của `MainWindow`. [Kết nối các control](../secure-browser-app/ui/mainwindow.cpp#L42)

## 6. Kiểm tra app hoàn chỉnh trên UI

Chạy app và xác nhận cửa sổ mở cùng trang trống. Sau đó dùng rule tạm và thử ba pha bật → tắt → bật. Đối chiếu trạng thái trên trang, log `ALLOWED` hoặc `BLOCKED` và bộ đếm. Cuối cùng đóng cửa sổ để kiểm tra tiến trình thoát. [Các bước thử trên UI](../README.md#4-kiểm-thử)
