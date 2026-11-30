# Xây dựng `secure-browser-app` từ đầu

Thứ tự mình đề xuất là **Qt Widgets → nhúng Chromium qua CEF → điều hướng → tích hợp SDK → chặn request → nối các nút AdBlock → smoke test**. Ở mỗi mốc, hãy build và xác nhận phần vừa thêm trước khi chuyển sang bước kế tiếp. Như vậy, nếu cửa sổ không hiển thị trang, bạn có thể khoanh vùng ở Qt/X11 hoặc CEF trước khi đưa SDK vào.

Hướng dẫn này là lộ trình dựng lại app theo source hiện tại trên **Linux x86_64 với X11 hoặc XWayland**. Mẫu Qt tối thiểu bên dưới đã build thành công. Cả **3 bài CTest và smoke test Chromium** của repo đều qua.

## 0. Chọn công cụ để xây dựng UI Qt 6

| Công cụ | Dùng để làm gì |
|---|---|
| **Qt Creator** | Viết C++, mở project CMake, build, chạy và debug. |
| **Qt Widgets** | Tạo `QMainWindow`, thanh công cụ, ô URL, nút AdBlock và vùng chứa Chromium. |
| **Qt Widgets Designer** | Kéo thả widget và lưu bố cục thành file `.ui`. Qt Creator mở file này trong chế độ **Design**. |
| **CMake + Ninja + GCC** | Cấu hình project, biên dịch và liên kết Qt, CEF và SDK. |

**Repo hiện tại dựng UI trực tiếp bằng C++ trong `main.cpp`.** Để làm theo đúng source, dùng Qt Creator làm IDE và tạo widget bằng code. Nếu bạn muốn kéo thả trước để hình dung bố cục, Qt Widgets Designer cũng phù hợp. [UI hiện tại](../secure-browser-app/src/main.cpp#L45) · [Qt Widgets Designer trong Qt Creator](https://doc.qt.io/qtcreator/creator-using-qt-designer.html)

**Cách mở repo hiện tại bằng Qt Creator:**

1. Mở `CMakeLists.txt` ở **thư mục gốc** repo.
2. Chọn kit **Desktop** có Qt 6, GCC và CMake. Dùng Ninja làm generator nếu tạo cấu hình mới.
3. Chọn cấu hình **Release**. Trong cấu hình CMake, đặt `SB_BUILD_APP=ON` và `CEF_ROOT` bằng đường dẫn tuyệt đối tới thư mục CEF đã giải nén.
4. Chọn target chạy **`secure_browser_demo`**. Có thể nhập `--url` hoặc `--rules` trong phần **Run Settings**. [Mở project trong Qt Creator](https://doc.qt.io/qtcreator/creator-project-opening.html) · [Chuẩn bị CEF và môi trường](../README.md#L5)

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
2. **Tách `main()` và `runBrowser()`.** Gọi `CefExecuteProcess()` trong `main()` trước khi tạo `QApplication`. Tiến trình con trả mã thoát tại đây. Tiến trình chính bước vào `runBrowser()`. Khi dựng lại trên Linux theo repo, giữ cấu trúc điểm vào hiện tại với `NO_STACK_PROTECTOR` ở `main()`. [Điểm vào hiện tại](../secure-browser-app/src/main.cpp#L331) · [Ghi chú tương thích CEF trên Linux](https://github.com/chromiumembedded/cef/issues/3912)
3. **Khởi tạo CEF và bơm message loop.** Tạo profile tạm, gọi `CefInitialize()` và dùng `QTimer` gọi `CefDoMessageLoopWork()` mỗi 10 ms. `CefRuntime::OnContextInitialized()` báo thời điểm có thể bắt đầu tạo browser. [Luồng khởi tạo](../secure-browser-app/src/main.cpp#L286)
4. **Nhúng browser.** Đặt `Qt::WA_NativeWindow` trên widget chứa trang. Lấy `winId()`, truyền vào `CefWindowInfo::SetAsChild()` rồi gọi `CreateBrowserSync()`. Nối sự kiện resize của widget với `XResizeWindow()` để Chromium lấp đầy vùng hiển thị. [Nhúng và resize Chromium](../secure-browser-app/src/main.cpp#L147)
5. **Triển khai đóng browser ngay ở mốc này.** `closeEvent()` yêu cầu `CloseBrowser(true)`. Khi nhận `OnBeforeClose()`, bỏ tham chiếu browser rồi thoát vòng lặp Qt. Gọi `CefShutdown()` sau khi event loop kết thúc. [Đóng cửa sổ](../secure-browser-app/src/main.cpp#L181)

**Build và test:** sau khi bổ sung các dependency CEF vào CMake của project thực hành, cấu hình bằng `cmake -S . -B build-cef -G Ninja -DCMAKE_BUILD_TYPE=Release -DCEF_ROOT="$CEF_ROOT"` rồi chạy `cmake --build build-cef --parallel 4`. Mở một trang HTML loopback đơn giản. Kiểm tra trang nằm **trong cửa sổ Qt**, vùng web đổi kích thước khi kéo cửa sổ và đóng cửa sổ thì tiến trình kết thúc.

## 3. Thêm điều hướng và đồng bộ thanh địa chỉ

Tạo `BrowserClient` trong `cef_bridge.h/.cpp`. Giữ widget và sự kiện nút bấm trong `BrowserWindow`, còn callback từ Chromium đi qua `BrowserClient`.

| Phần cần viết | Cách kiểm tra sau khi build |
|---|---|
| Enter trong ô URL → chuẩn hóa URL → `GetMainFrame()->LoadURL()` | Nhập một URL HTTP(S) hợp lệ và xác nhận trang tải. Nhập chuỗi sai rồi kiểm tra thông báo. |
| `OnAddressChange()` → cập nhật ô URL cho main frame | Bấm link trong trang và xem thanh địa chỉ đổi theo. |
| Back, Forward, Reload → các hàm tương ứng của `CefBrowser` | Mở hai trang rồi thử lần lượt ba nút. |
| `OnLoadError()` → đưa thông báo lên UI | Mở một cổng loopback không có server và kiểm tra trạng thái lỗi. |

Build lại ở mỗi thay đổi với `cmake --build build-cef --parallel 4`. [Callback điều hướng](../secure-browser-app/src/cef_bridge.cpp) · [Điều hướng từ UI](../secure-browser-app/src/main.cpp#L78)

## 4. Nối app với SDK, sau đó mới chặn request

**Đầu tiên, chỉ nối vòng đời và cấu hình SDK.** Thêm `SecureBrowser::static` vào target. Trong `runBrowser()`, gọi `sb_sdk_create()`, nạp bộ rule rồi mới khởi tạo CEF. App giữ handle bằng `unique_ptr` với `sb_sdk_destroy` làm deleter. Browser và adapter mượn handle, còn app hủy nó sau `CefShutdown()`. [Vòng đời SDK trong app](../secure-browser-app/src/main.cpp#L272)

**Sau đó, viết adapter trong `cef_request_adapter.cpp`:**

1. `BrowserClient::GetResourceRequestHandler()` tạo `RequestBridge` cho request.
2. Trong `OnBeforeResourceLoad()`, lấy URL, nguồn khởi phát và loại tài nguyên, rồi dựng `sb_request_t`.
3. Gọi `sb_adblock_check_request()`. Với tài nguyên bị chặn, trả `RV_CANCEL`. Với trang chính bị chặn, trả trang **403 nội bộ** qua `GetResourceHandler()`. Request được phép hoặc gặp lỗi SDK thì tiếp tục.
4. In `domain ALLOWED` hoặc `domain BLOCKED` để đối chiếu kết quả ngay trên terminal. [Adapter hiện tại](../secure-browser-app/src/cef_request_adapter.cpp#L31)

**Từ mốc này, có thể dùng lệnh build đầy đủ của repo để kiểm tra cả app và SDK.** Chạy từ thư mục gốc:

```bash
CEF_ROOT="$(./scripts/fetch-cef-linux64.sh)"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_APP=ON -DCEF_ROOT="$CEF_ROOT"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

Kiểm tra SDK qua CTest trước. Sau đó bật `python3 secure-browser-app/demo/server.py` ở terminal riêng và mở `./build/bin/secure_browser_demo`. `content.js` và `essential.js` phải tải được, còn `banner.js` bị chặn. Có thể mở trực tiếp `http://127.0.0.2:8765/banner.js` khi AdBlock bật để kiểm tra nhánh **chặn trang chính**.

## 5. Nối điều khiển AdBlock vào UI

Thêm từng control và kiểm tra ngay sau khi nối signal:

| Control | Code cần nối | Test sau khi build |
|---|---|---|
| **AdBlock on/off** | `QPushButton::toggled` → `sb_adblock_set_enabled()` → cập nhật nhãn → reload. | Tắt thì banner hiện, bật lại thì banner biến mất. |
| **Load rules** | `QFileDialog` → `sb_adblock_load_rules()` → reload nếu thành công hoặc hiện lỗi khi file sai. | Nạp file hợp lệ rồi thử file có một dòng sai. UI báo lỗi và bộ rule trước đó tiếp tục hoạt động. |
| **Blocked this session** | `QTimer` 200 ms → `sb_adblock_get_stats()` → cập nhật `QLabel`. | Trong phiên mới với fixture, kiểm tra số lượt chặn đi theo `1 → 1 → 2`. |

Phần này nằm trong constructor của `BrowserWindow`. [Kết nối các control](../secure-browser-app/src/main.cpp#L100)

## 6. Tự động hóa luồng cuối bằng smoke test

`server.py` cung cấp một trang thử nghiệm và ba script. App chạy với `--smoke-test` sẽ kiểm tra kết quả mà trang báo qua `document.title`. `smoke_test.py` tự khởi động fixture, chạy trình duyệt và lấy mã thoát. [Fixture](../secure-browser-app/demo/server.py) · [Smoke test](../secure-browser-app/demo/smoke_test.py)

Dừng server đã bật thủ công để nhường cổng `8765`, rồi chạy:

```bash
xvfb-run -a python3 secure-browser-app/demo/smoke_test.py \
  build/bin/secure_browser_demo
```

Kết quả đạt là **ba dòng `PASS`**, banner đổi đúng theo trạng thái bật → tắt → bật, và script nội dung cùng script có ngoại lệ đều chạy qua cả ba pha. Đây là mốc xác nhận toàn bộ luồng, từ **UI Qt → SDK → callback CEF → nội dung hiển thị**.
