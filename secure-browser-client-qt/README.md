# Secure Browser Qt Client

Project Qt 6 Widgets độc lập. Client dùng gói **Secure Browser SDK 1.1.0 kèm CEF** qua `find_package(SecureBrowser)` và liên kết `SecureBrowser::shared`. Chromium hiển thị trong vùng `browserView` qua API nhúng cửa sổ con X11. Chạy trên Linux x86_64 với X11 hoặc XWayland.

## Mở trong Qt Creator

1. Build và cài gói SDK 1.1.0 vào `../stage/secure-browser-sdk-browser-1.1.0-linux-x86_64/` theo các lệnh bên dưới. Nếu cài nơi khác, dùng đường dẫn đó làm `CMAKE_PREFIX_PATH` trong cấu hình CMake.
2. Mở `CMakeLists.txt` của client bằng **File → Open File or Project**. Chọn preset **Desktop Qt 6 (CMake preset)** rồi bấm **Configure Project**. Máy cần Qt 6 Widgets, CMake 3.24 trở lên và Ninja.
3. Mở `ui/mainwindow.ui` ở chế độ **Design**. Form có thanh điều hướng, nút bật/tắt AdBlock, vùng `browserView` và thanh trạng thái. Giữ các `objectName` khi chỉnh bố cục vì `mainwindow.cpp` dùng chúng để nối tín hiệu Qt với SDK.
4. Chọn target `secure_browser_qt_client` và bấm **Run** (`Ctrl+R`). Với EasyList đã được nhập, mở một domain có trong `bin/easylist.rules`, ví dụ `https://adform.net/` nếu danh sách hiện tại có domain đó. Thanh trạng thái hiển thị số request đã chặn và cho phép.

Qt Creator có thể giữ đường dẫn SDK cũ trong cấu hình build của project. CMake kiểm tra phiên bản của gói và cũng tìm SDK 1.1.0 trong `stage/` của repo. Nếu vẫn gặp lỗi `find_package(SecureBrowser 1.1)`, kiểm tra bản SDK đã được cài và kiểm tra `CMAKE_PREFIX_PATH` trong **Projects → Build → CMake** nếu bạn dùng prefix khác.

## Build từ terminal

Từ thư mục gốc workspace, build và cài SDK kèm CEF rồi build client.

```bash
sdk_prefix="$PWD/stage/secure-browser-sdk-browser-1.1.0-linux-x86_64"
cmake -S secure-browser-sdk -B build/sdk -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSB_BUILD_BROWSER=ON -DSB_BUNDLE_CEF=ON
cmake --build build/sdk
cmake --install build/sdk --prefix "$sdk_prefix"

cd secure-browser-client-qt
cmake --preset desktop
cmake --build --preset desktop

./build/desktop/bin/secure_browser_qt_client
```

## Bộ rule AdBlock mặc định

Lần build đầu, CMake tải EasyList chính thức, chuyển rule domain dạng `||hostname^` thành `block-domain` rồi ghép với `default-adblock.rules` vào `bin/easylist.rules`. Đây là file duy nhất client truyền vào `sb_adblock_load_rules()` khi khởi động. Bộ mặc định bổ sung các host phân phối quảng cáo của VnExpress, gồm eClick và Google Ad Manager. Một số ngoại lệ theo host trong EasyList được xử lý bằng cách bỏ mục nhập có phạm vi chồng lấn. CSS, wildcard, regex và điều kiện theo loại tài nguyên hoặc site nguồn cần cú pháp lọc đầy đủ hơn. [Rule mặc định trong repo](default-adblock.rules) · [EasyList chính thức](https://easylist.to/) · [Giấy phép bộ rule](https://easylist.to/pages/licence.html)

Tùy chọn `--rules /duong-dan/file.rules` đổi đường dẫn mà hàm nạp mặc định nhận cho lần chạy đó. SDK dùng đúng một file. Có thể thử màn hình chặn bằng cách truyền file mẫu `--rules "$PWD/adblock.rules" --url https://ads.example.test/` từ thư mục client. Bộ đếm **Blocked / Allowed** cộng dồn đến khi đóng chương trình. [File rule mẫu](adblock.rules)

Để cập nhật EasyList, chạy lệnh sau từ thư mục client rồi mở lại trình duyệt:

```bash
cmake --build --preset desktop --target update_easylist
```

Nếu môi trường build không có Internet, cấu hình `-DSB_EASYLIST_SOURCE=/duong-dan/easylist.txt` để nhập từ file đã tải. Khi lần tải đầu thất bại, build báo cảnh báo và dùng `default-adblock.rules`. Khi cập nhật thất bại, client giữ bộ rule đã tạo trước đó.

## Sửa lỗi `The SUID sandbox helper binary was found, but is not configured correctly`

Khi Chromium cần SUID sandbox, `bin/chrome-sandbox` phải thuộc `root:root` và có quyền `4755`. Bản giải nén vào `stage/` thuộc user hiện tại và thường có quyền `755`. Chromium ưu tiên helper cạnh subprocess, nên cần cấu hình ngay tại đường dẫn `bin/chrome-sandbox` mà log báo. [Mã kiểm tra helper của Chromium](https://chromium.googlesource.com/chromium/src/+/464aa0583bd49069e60cec7f24b2f78cb5b19212/sandbox/linux/suid/client/setuid_sandbox_host.cc#135)

Trên máy đã cài Google Chrome với helper tương thích, kiểm tra rồi trỏ bản SDK cục bộ tới helper đó. Chạy một lần từ thư mục gốc workspace trên bản giải nén mới. Đổi `sdk_bin` sang thư mục `bin/` của prefix đã chọn khi thử bản build từ source.

```bash
sdk_bin="$PWD/stage/secure-browser-sdk-browser-1.1.0-linux-x86_64/bin"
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
