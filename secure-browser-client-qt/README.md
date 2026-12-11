# Secure Browser Qt Client

Project Qt 6 Widgets độc lập. Client dùng gói **Secure Browser SDK kèm CEF** từ phiên bản 2.3 qua `find_package(SecureBrowser)` và liên kết `SecureBrowser::shared`. Chromium hiển thị trong vùng `browserView` qua API nhúng cửa sổ con X11. Chạy trên Linux x86_64 với X11 hoặc XWayland.

## Mở trong Qt Creator

1. Build và cài gói SDK vào `../stage/secure-browser-sdk-browser-linux-x86_64/` theo các lệnh bên dưới. Nếu cài nơi khác, dùng đường dẫn đó làm `CMAKE_PREFIX_PATH` trong cấu hình CMake.
2. Mở `CMakeLists.txt` của client bằng **File → Open File or Project**. Chọn preset **Desktop Qt 6 (CMake preset)** rồi bấm **Configure Project**. Máy cần Qt 6 Widgets, CMake 3.24 trở lên và Ninja.
3. Mở `ui/mainwindow.ui` ở chế độ **Design**. Form có thanh điều hướng, vùng `browserView` và thanh trạng thái. Giữ các `objectName` khi chỉnh bố cục vì `mainwindow.cpp` dùng chúng để nối tín hiệu Qt với SDK.
4. Chọn target `secure_browser_qt_client` và bấm **Run** (`Ctrl+R`). Dùng thanh địa chỉ để mở trang web hoặc truyền `--url https://example.com/` trong đối số chạy.

Qt Creator có thể giữ đường dẫn SDK cũ trong cấu hình build của project. Nếu gặp lỗi `find_package(SecureBrowser 2.3)`, kiểm tra gói đã được cài lại trong `stage/` hoặc kiểm tra `CMAKE_PREFIX_PATH` trong **Projects → Build → CMake** nếu bạn dùng prefix khác.

## Build từ terminal

Từ thư mục gốc workspace, build và cài SDK kèm CEF rồi build client.

```bash
sdk_prefix="$PWD/stage/secure-browser-sdk-browser-linux-x86_64"
cmake -S secure-browser-sdk -B build/sdk -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSB_BUILD_BROWSER=ON -DSB_BUNDLE_CEF=ON
cmake --build build/sdk
cmake --install build/sdk --prefix "$sdk_prefix"

cd secure-browser-client-qt
cmake --preset desktop
cmake --build --preset desktop

./build/desktop/bin/secure_browser_qt_client
```

## Chạy với AdBlock

CMake chép bộ rule cục bộ `rules/easylist.rules` thành `bin/adblock.rules` cạnh executable. Mở trang và gạt công tắc **AdBlock** cạnh thanh địa chỉ để bật hoặc tắt. Khi đổi trạng thái, app tải lại trang. Thanh trạng thái hiển thị **Blocked requests** và **Allowed requests** tích lũy trong phiên.

Để nạp bộ rule khác và bắt đầu với AdBlock bật, chạy từ thư mục `secure-browser-client-qt`:

```bash
./build/desktop/bin/secure_browser_qt_client \
  --adblock-rules rules/easylist.rules \
  --url https://vnexpress.net/
```

Trong Qt Creator, đặt cùng đối số ở **Projects → Run → Command line arguments**. Dùng đường dẫn tuyệt đối tới file rule nếu thư mục chạy khác thư mục client. Chạy bình thường để bắt đầu phiên với AdBlock tắt. Khi tắt, bộ đếm được giữ và các request mới đi qua bộ lọc được cộng vào **Allowed requests**.

Nếu vẫn thấy quảng cáo khi AdBlock bật, kiểm tra domain của tài nguyên quảng cáo với file rule đang nạp. Bộ mặc định chặn theo domain, gồm `scdn.eclick.vn`. Quảng cáo nằm sẵn trong HTML hoặc khung quảng cáo rỗng có thể vẫn hiển thị vì app chưa áp dụng rule ẩn phần tử. Sau khi đổi file rule trong source, build lại client để CMake cập nhật `bin/adblock.rules`, rồi khởi động lại app.

## Sửa lỗi `The SUID sandbox helper binary was found, but is not configured correctly`

Khi Chromium cần SUID sandbox, `bin/chrome-sandbox` phải thuộc `root:root` và có quyền `4755`. Bản giải nén vào `stage/` thuộc user hiện tại và thường có quyền `755`. Chromium ưu tiên helper cạnh subprocess, nên cần cấu hình ngay tại đường dẫn `bin/chrome-sandbox` mà log báo. [Mã kiểm tra helper của Chromium](https://chromium.googlesource.com/chromium/src/+/464aa0583bd49069e60cec7f24b2f78cb5b19212/sandbox/linux/suid/client/setuid_sandbox_host.cc#135)

Trên máy đã cài Google Chrome với helper tương thích, kiểm tra rồi trỏ bản SDK cục bộ tới helper đó. Chạy một lần từ thư mục gốc workspace trên bản giải nén mới. Đổi `sdk_bin` sang thư mục `bin/` của prefix đã chọn khi thử bản build từ source.

```bash
sdk_bin="$PWD/stage/secure-browser-sdk-browser-linux-x86_64/bin"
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

`main.cpp` tạo SDK và lấy helper cùng tài nguyên CEF từ package đã cài. `mainwindow.cpp` gọi `sb_runtime_poll()`, truyền `browserView->winId()` vào `sb_browser_create_child()` và chờ Chromium đóng trước khi giải phóng runtime. [Hướng dẫn của gói SDK](../secure-browser-sdk/CLIENT_GUIDE.md)

Thanh địa chỉ nhận URL trang chính qua `sb_browser_set_address_callback()`. Để kiểm tra, mở lần lượt trang A và B rồi bấm **Back** và **Forward**. Thanh địa chỉ hiển thị A khi quay lại và B khi tiến tới. [Luồng xử lý và sơ đồ sequence](../docs/qt-address-bar-flow.md)

Các file trong [`rules/`](rules/) là bộ rule cục bộ để thử AdBlock.
