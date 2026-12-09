# Secure Browser SDK

SDK cung cấp C API cho browser CEF và AdBlock. `sb_sdk` sở hữu `CefRuntime`, `BrowserManager` và `SecurityManager`. Browser Manager quản lý một browser. Host có thể nhúng cửa sổ con X11, mở cửa sổ riêng do CEF quản lý hoặc dùng OSR để nhận khung hình BGRA. CEF Adapter chuyển request tới AdBlock trong cả ba chế độ. [Kiến trúc](../req.md) · [Design và sequence AdBlock](../docs/adblock.md)

## Build và cài đặt

Bản browser dùng CEF 158 trên Linux x86_64 và cần thư viện phát triển X11, ví dụ `libx11-dev` trên Ubuntu. Chế độ nhúng cần X11 hoặc XWayland khi chạy. CEF wrapper dùng C++20. Policy AdBlock có thể build riêng bằng C++17.

```bash
cmake -S secure-browser-sdk -B build/sdk -G Ninja \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build/sdk
cmake --install build/sdk --prefix "$PWD/build/sdk-install"
```

CMake tự tìm bản CEF 158 minimal đã giải nén trong `third_party/` khi thư mục này có đúng một bản phù hợp. Đặt `-DCEF_ROOT=/duong-dan-tuyet-doi/cef` cho vị trí khác.

### Tạo gói browser kèm CEF

```bash
cmake -S secure-browser-sdk -B build/sdk-bundle -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSB_BUNDLE_CEF=ON
cmake --build build/sdk-bundle

bundle=secure-browser-sdk-browser-1.1.0-linux-x86_64
cmake --install build/sdk-bundle --prefix "$PWD/stage/$bundle"
tar -C stage -czf "stage/$bundle.tar.gz" "$bundle"
```

Gói cài đặt có thư viện SDK, CEF runtime trong `bin/`, giấy phép CEF, hướng dẫn và ví dụ client C. Client tìm SDK bằng `CMAKE_PREFIX_PATH`; CMake package tự tìm CEF theo đường dẫn tương đối trong gói. [Hướng dẫn sử dụng gói](CLIENT_GUIDE.md)

Chế độ chỉ build policy

```bash
cmake -S secure-browser-sdk -B build/sdk-core -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSB_BUILD_BROWSER=OFF
cmake --build build/sdk-core
```

Ứng dụng độc lập tìm gói bằng `find_package(SecureBrowser CONFIG REQUIRED)` và liên kết `SecureBrowser::static` hoặc `SecureBrowser::shared`. Đưa prefix cài SDK vào `CMAKE_PREFIX_PATH`. Với bản build `SB_BUNDLE_CEF=OFF`, giữ đúng bản CEF đã dùng khi build hoặc cấu hình `CEF_ROOT` tới bản tương thích. Target CMake của gói browser đưa `libcef.so` vào dependencies của executable khi link. Với host tải SDK động sau lúc khởi động, thư viện CEF trên Linux cần được nạp trước libc, ví dụ bằng `LD_PRELOAD` trỏ tới đúng `libcef.so`. [Chromium Linux close interposer](https://chromium.googlesource.com/chromium/src/+/HEAD/base/files/scoped_file_linux.cc)

## Tích hợp browser C API

1. Tạo `sb_sdk_t` bằng `sb_sdk_create()`. Chọn `sb_adblock_load_rules()` cho bộ mặc định hoặc `sb_adblock_load_custom_rules()` cho bộ custom. Mỗi lần nạp thành công thay toàn bộ rule đang dùng. C API policy dùng được trước lúc chạy CEF.
2. Đặt `secure_browser_subprocess` và các binary từ `CEF_ROOT/Release/` trong thư mục runtime của host. Đặt tài nguyên CEF gồm `icudtl.dat`, `.pak` và `locales/` cạnh executable theo bố cục CEF. Cấu hình sandbox theo nền tảng và giữ quyền hợp lệ của `chrome-sandbox` nếu máy dùng helper này.
3. Trên main thread, chọn `sb_runtime_initialize_windowed()` cho cửa sổ riêng hoặc `sb_runtime_initialize()` cho OSR. Truyền `argc`, `argv` và đường dẫn tuyệt đối tới helper executable, resources, locales và thư mục profile có quyền ghi. Một tiến trình khởi tạo CEF một lần.
4. Gọi `sb_runtime_poll()` định kỳ. Khi `is_ready` bằng 1, dùng `sb_browser_create_window()` với URL và kích thước ban đầu cho cửa sổ riêng. Với OSR, dùng `sb_browser_create()` với URL, viewport và callback `on_frame`.
5. Với cửa sổ riêng, CEF hiển thị trang và nhận sự kiện native. Với OSR, host đọc buffer BGRA qua `width`, `height` và `stride`, rồi sao chép trước khi callback trả về nếu cần vẽ sau. Host chuyển viewport và input qua C API.
6. Đóng browser bằng nút đóng của cửa sổ CEF hoặc gọi `sb_browser_close()`. Tiếp tục poll và đọc `sb_browser_is_closed()`, rồi gọi `sb_browser_release()`, `sb_runtime_shutdown()` và `sb_sdk_destroy()` theo thứ tự.

Các API browser/runtime được gọi trên cùng main thread. Callback frame dùng buffer mượn và được gọi trên luồng UI của host trong mô hình pump này. Giữ `user_data` sống đến khi browser đã đóng. Host có thể đưa lệnh SDK phát sinh từ callback vào hàng đợi của event loop. [Public browser C API](include/secure_browser/browser.h) · [Tích hợp message loop CEF](https://github.com/chromiumembedded/cef/blob/master/docs/general_usage.md#message-loop-integration) · [Sandbox CEF](https://github.com/chromiumembedded/cef/blob/master/docs/sandbox_setup.md)

### Nhúng cửa sổ con X11

1. Gọi `sb_runtime_initialize_x11()` rồi poll đến khi SDK sẵn sàng.
2. Gọi `sb_browser_create_child()` với XID của cửa sổ cha trên cùng `DISPLAY`, URL và kích thước theo pixel X11. SDK tạo cửa sổ con bằng `CefWindowInfo::SetAsChild()`.
3. Gọi `sb_browser_resize_child()` khi vùng chứa đổi kích thước. Hệ thống cửa sổ chuyển input đến Chromium.
4. Gọi `sb_browser_close()` và giữ cửa sổ cha còn sống đến khi SDK báo browser đã đóng. Sau đó giải phóng handle và dừng runtime.
