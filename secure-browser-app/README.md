# App Qt dùng Secure Browser SDK

## Build

Từ thư mục gốc, build SDK có browser, cài package rồi build App Qt độc lập.

```bash
cmake -S secure-browser-sdk -B build/sdk -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/sdk
cmake --install build/sdk --prefix "$PWD/build/sdk-install"

cmake -S secure-browser-app -B build/app -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PWD/build/sdk-install"
cmake --build build/app
./build/app/bin/secure_browser_demo --url https://example.com/
```

App cần Qt 6 Widgets và X11 hoặc XWayland trên desktop Linux. Qt dùng backend `xcb` và CEF dùng X11 trên cùng `DISPLAY`. CMake tìm SDK bằng `find_package()`, liên kết `SecureBrowser::static` và đặt helper CEF, tài nguyên runtime cùng `adblock.rules` trong thư mục `bin/`. [Hướng dẫn build SDK](../secure-browser-sdk/README.md)

## Chỉnh giao diện trong Qt Creator

1. Mở `secure-browser-app/CMakeLists.txt` trong Qt Creator và chọn kit **Desktop Qt 6**.
2. Tại cấu hình CMake, đặt `SecureBrowser_DIR` thành đường dẫn tuyệt đối tới thư mục `build/sdk-install/lib/cmake/SecureBrowser`.
3. Mở `ui/mainwindow.ui` ở chế độ **Design**. Form chứa thanh điều hướng, nút AdBlock, vùng hiển thị `browserView` và status bar.
4. Dùng target `secure_browser_demo` để build và chạy. Website hiển thị trong vùng `browserView` của cửa sổ **Secure Browser**.

[Form Qt Designer](ui/mainwindow.ui)

## App gọi SDK thế nào?

| Thành phần | Cách dùng SDK |
|---|---|
| `main.cpp` | Tạo SDK, nạp rule, chuẩn bị profile riêng và gọi `sb_runtime_initialize_x11()`. Có tùy chọn `--url` và `--rules`. |
| `MainWindow` | Dùng `QTimer` gọi `sb_runtime_poll()`. Khi SDK báo sẵn sàng, lấy `browserView->winId()` và truyền XID cùng kích thước pixel vào `sb_browser_create_child()`. |
| Cửa sổ con Chromium | SDK gọi `SetAsChild()`. CEF vẽ trực tiếp vào cửa sổ con và nhận input native. Khi vùng Qt đổi kích thước, `sb_browser_resize_child()` cập nhật cửa sổ con. |
| Khi đóng App | Qt giữ vùng chứa còn sống và tiếp tục poll đến khi CEF báo browser đã đóng, giải phóng browser rồi dừng runtime. |

Ô **Open a URL** hiển thị URL được nhập gần nhất. Khi người dùng bấm link hoặc trang redirect, ô này tiếp tục hiển thị URL đã nhập.

Bật AdBlock sẽ tải lại trang hiện tại. Nếu URL tài liệu chính khớp rule chặn, App hiển thị **Page blocked by AdBlock**.

App nạp `adblock.rules` cạnh executable khi khởi động. File mặc định có rule cho demo loopback. Sau khi sửa file nguồn `secure-browser-app/adblock.rules`, build lại App để CMake cập nhật bản sao trong `bin/`, rồi mở lại App. Tùy chọn `--rules` cho phép mở App với file vừa sửa mà không cần build lại. Di chuột lên bộ đếm để xem đường dẫn file rule đang dùng.

```mermaid
flowchart LR
    Form["Form Qt Designer"] --> UI["MainWindow"]
    UI -->|"Tạo, điều hướng, AdBlock"| API["Secure Browser C API"]
    API --> Engine["SDK · CEF và AdBlock"]
    View["browserView · QWidget native"] -->|"XID và kích thước pixel"| API
    Engine -->|"SetAsChild()"| Content["Cửa sổ con Chromium"]
    Content -->|"Hiển thị trong vùng Qt"| View
```

## Thử chặn quảng cáo trên VnExpress

Bỏ dấu `#` ở đầu các dòng `block-domain` trong phần VnExpress của file `secure-browser-app/adblock.rules`. Chạy lệnh sau từ thư mục gốc của repo.

```bash
./build/app/bin/secure_browser_demo \
  --rules "$PWD/secure-browser-app/adblock.rules" \
  --url https://vnexpress.net/
```

Khi **AdBlock on**, mở trang chủ hoặc một bài báo rồi xem bộ đếm **Blocked** ở status bar. Bấm **AdBlock off** để tải lại trang mà không áp dụng rule. Bộ đếm cộng dồn đến khi đóng App. [Bộ rule](adblock.rules)

Bộ lọc hoạt động ở tầng request. Khung quảng cáo trống do HTML của trang tạo ra có thể vẫn hiện.
