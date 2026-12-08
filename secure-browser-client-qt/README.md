# Secure Browser Qt Client

Project Qt 6 Widgets độc lập. Client dùng gói **Secure Browser SDK 1.0.0 kèm CEF** qua `find_package(SecureBrowser)` và liên kết `SecureBrowser::shared`. Chromium hiển thị trong vùng `browserView` qua API nhúng cửa sổ con X11. Chạy trên Linux x86_64 với X11 hoặc XWayland.

## Mở trong Qt Creator

1. Đặt thư mục SDK đã giải nén tại `../stage/secure-browser-sdk-browser-1.0.0-linux-x86_64/` tương đối với project. Nếu đặt nơi khác, dùng đường dẫn đó làm `CMAKE_PREFIX_PATH` trong cấu hình CMake.
2. Mở `CMakeLists.txt` của client bằng **File → Open File or Project**. Chọn preset **Desktop Qt 6 (CMake preset)** rồi bấm **Configure Project**. Máy cần Qt 6 Widgets, CMake 3.24 trở lên và Ninja.
3. Mở `ui/mainwindow.ui` ở chế độ **Design**. Form có thanh điều hướng, nút bật/tắt AdBlock, vùng `browserView` và thanh trạng thái. Giữ các `objectName` khi chỉnh bố cục vì `mainwindow.cpp` dùng chúng để nối tín hiệu Qt với SDK.
4. Chọn target `secure_browser_qt_client` và bấm **Run** (`Ctrl+R`). Để kiểm tra AdBlock, nhập `https://ads.example.test/` vào ô địa chỉ rồi nhấn Enter. Thanh trạng thái hiển thị số request đã chặn và cho phép.

## Build từ terminal

Từ thư mục gốc của workspace, kiểm tra và giải nén archive nếu chưa có thư mục SDK:

```bash
cd stage
sha256sum -c secure-browser-sdk-browser-1.0.0-linux-x86_64.tar.gz.sha256
tar -xzf secure-browser-sdk-browser-1.0.0-linux-x86_64.tar.gz
cd ../secure-browser-client-qt
cmake --preset desktop
cmake --build --preset desktop

./build/desktop/bin/secure_browser_qt_client --url https://ads.example.test/
```

Client nạp `adblock.rules` cạnh executable. Rule mẫu chặn `ads.example.test` và hiển thị **Page blocked by AdBlock**. Để dùng bộ rule khác, truyền `--rules /duong-dan/adblock.rules`. Sau khi sửa file rule nguồn, build lại client để CMake cập nhật bản sao. Bộ đếm **Blocked / Allowed** cộng dồn đến khi đóng chương trình. Ô địa chỉ giữ URL được nhập gần nhất.

## Sửa lỗi `The SUID sandbox helper binary was found, but is not configured correctly`

Khi Chromium cần SUID sandbox, `bin/chrome-sandbox` phải thuộc `root:root` và có quyền `4755`. Bản giải nén vào `stage/` thuộc user hiện tại và thường có quyền `755`. Chromium ưu tiên helper cạnh subprocess, nên cần cấu hình ngay tại đường dẫn `bin/chrome-sandbox` mà log báo. [Mã kiểm tra helper của Chromium](https://chromium.googlesource.com/chromium/src/+/464aa0583bd49069e60cec7f24b2f78cb5b19212/sandbox/linux/suid/client/setuid_sandbox_host.cc#135)

Trên máy đã cài Google Chrome với helper tương thích, kiểm tra rồi trỏ bản SDK cục bộ tới helper đó. Chạy một lần từ thư mục gốc workspace trên bản giải nén mới:

```bash
sdk_bin="$PWD/stage/secure-browser-sdk-browser-1.0.0-linux-x86_64/bin"
helper=/opt/google/chrome/chrome-sandbox

if [ "$(stat -Lc '%u:%g:%a' "$helper")" = '0:0:4755' ] &&
   [ -f "$sdk_bin/chrome-sandbox" ] && [ ! -L "$sdk_bin/chrome-sandbox" ] &&
   [ ! -e "$sdk_bin/chrome-sandbox.bundled" ]; then
    mv -- "$sdk_bin/chrome-sandbox" "$sdk_bin/chrome-sandbox.bundled" &&
        ln -s -- "$helper" "$sdk_bin/chrome-sandbox"
fi
stat -Lc '%U:%G %a %n' "$sdk_bin/chrome-sandbox"
```

Khi kết quả là `root:root 4755`, bấm **Run** lại trong Qt Creator. Nếu máy chưa có helper tương thích, quản trị viên có thể cài helper của đúng bản CEF đã xác minh vào một thư mục do root quản lý trên phân vùng hỗ trợ SUID, rồi trỏ `bin/chrome-sandbox` tới đường dẫn đó. [Tài liệu Chromium về SUID sandbox](https://chromium.googlesource.com/chromium/src/+/main/docs/linux/suid_sandbox_development.md)

## Tích hợp SDK trong client

`main.cpp` tạo SDK, nạp rule và lấy helper cùng tài nguyên CEF từ package đã cài. `mainwindow.cpp` gọi `sb_runtime_poll()`, truyền `browserView->winId()` vào `sb_browser_create_child()` và chờ Chromium đóng trước khi giải phóng runtime. [Hướng dẫn của gói SDK](../secure-browser-sdk/CLIENT_GUIDE.md)
