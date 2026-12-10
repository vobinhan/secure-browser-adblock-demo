# Secure Browser SDK

SDK 2.2 cung cấp C API cho browser CEF. `sb_sdk` sở hữu `CefRuntime` và `BrowserManager`. Host có thể nhúng cửa sổ con X11, mở cửa sổ CEF riêng hoặc dùng OSR để nhận khung hình BGRA. [Kiến trúc](../req.md)

SDK 2.2 dùng SONAME `libsecure_browser.so.2`. Client đang dùng API AdBlock của bản 1.x cần dùng thư viện major 1 cho đến khi chuyển sang API browser của bản 2.0. [Thay đổi phiên bản](../CHANGELOG.md)

## Build và cài đặt

Bản browser dùng CEF 158 trên Linux x86_64 và cần thư viện phát triển X11, ví dụ `libx11-dev` trên Ubuntu. Chế độ nhúng cần X11 hoặc XWayland khi chạy. CEF wrapper dùng C++20. SDK core có thể build riêng bằng C++17 để dùng API quản lý instance và đọc phiên bản.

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

bundle=secure-browser-sdk-browser-linux-x86_64
cmake --install build/sdk-bundle --prefix "$PWD/stage/$bundle"
tar -C stage -czf "stage/$bundle.tar.gz" "$bundle"
```

Gói cài đặt có thư viện SDK, CEF runtime và subprocess trong `bin/`, giấy phép CEF và hướng dẫn. Client tìm SDK bằng `CMAKE_PREFIX_PATH`. CMake package tự tìm CEF theo đường dẫn tương đối trong gói. [Hướng dẫn sử dụng gói](CLIENT_GUIDE.md)

### Build SDK core

```bash
cmake -S secure-browser-sdk -B build/sdk-core -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSB_BUILD_BROWSER=OFF
cmake --build build/sdk-core
```

Ứng dụng độc lập tìm gói bằng `find_package(SecureBrowser 2.2 CONFIG REQUIRED)` và liên kết `SecureBrowser::static` hoặc `SecureBrowser::shared`. Đưa prefix cài SDK vào `CMAKE_PREFIX_PATH`. Với bản build `SB_BUNDLE_CEF=OFF`, giữ đúng bản CEF đã dùng khi build hoặc cấu hình `CEF_ROOT` tới bản tương thích. Target CMake của gói browser đưa `libcef.so` vào dependencies của executable khi link. Với host tải SDK động sau lúc khởi động, thư viện CEF trên Linux cần được nạp trước libc, ví dụ bằng `LD_PRELOAD` trỏ tới đúng `libcef.so`. [Chromium Linux close interposer](https://chromium.googlesource.com/chromium/src/+/HEAD/base/files/scoped_file_linux.cc)

## CEF subprocess

`cef_subprocess.cpp` là điểm vào của executable `secure_browser_subprocess`. CEF khởi chạy helper này khi cần một tiến trình con, chẳng hạn renderer. Hàm `main()` gọi `CefExecuteProcess()` để CEF chạy tiến trình con và trả mã thoát. [Mã nguồn helper](src/cef_runtime/cef_subprocess.cpp)

1. CMake build helper và cung cấp target `SecureBrowser::subprocess`. Gói SDK kèm CEF cài executable vào `bin/`. [CMake của CEF Runtime](src/cef_runtime/CMakeLists.txt) · [Hướng dẫn dùng gói](CLIENT_GUIDE.md)
2. Qt lấy đường dẫn helper từ target CMake và truyền vào `sb_runtime_config_t.subprocess_path`. [CMake của Qt client](../secure-browser-client-qt/CMakeLists.txt) · [Điểm vào Qt client](../secure-browser-client-qt/ui/main.cpp)
3. `CefRuntime::initialize()` kiểm tra đường dẫn tuyệt đối, sự tồn tại và quyền thực thi của file. Sau đó, runtime gán đường dẫn vào `CefSettings::browser_subprocess_path` trước khi gọi `CefInitialize()`. [Khởi tạo CEF](src/cef_runtime/runtime.cpp)

**Với bản browser hiện tại, cần giữ file này.** Xóa source làm target helper lỗi build. Nếu gói đã cài thiếu executable hoặc file mất quyền thực thi, SDK trả `SB_ERROR_IO` khi khởi tạo. Bản core-only dùng `-DSB_BUILD_BROWSER=OFF` loại helper khỏi cấu hình build.

Trên Linux, CEF cũng có thể chạy tiến trình con bằng chính executable của ứng dụng. Khi dùng mô hình này, host phải gọi `CefExecuteProcess()` ngay đầu `main()` và kết thúc nhánh tiến trình con trước khi tạo UI. SDK cần hỗ trợ `subprocess_path` rỗng để CEF chọn executable của host. Helper riêng giúp các host dùng SDK qua C API giữ điểm vào hiện tại.

## Tích hợp browser C API

1. Tạo `sb_sdk_t` bằng `sb_sdk_create(NULL, &sdk)`.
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

### Chặn request bằng AdBlock

AdBlock mặc định tắt trên từng SDK instance. Dùng hai hàm dưới đây sau khi tạo `sdk` để nạp file cục bộ và bật lọc. Có thể gọi trước khi khởi tạo CEF. Hai hàm trả `SB_OK` khi thành công.

```c
sb_status_t status = sb_sdk_adblock_load_rules(sdk, "/path/to/adblock.rules");
if (status == SB_OK) {
    status = sb_sdk_adblock_set_enabled(sdk, 1);
}
```

Khi bật, CEF nhận resource handler qua `GetResourceRequestHandler()`. Tại `OnBeforeResourceLoad()`, handler chuyển URL và loại tài nguyên cho `SecurityManagerAdapter::checkResourceRequest()`. CEF hủy request khi handler trả `RV_CANCEL`. Nếu policy cho phép hoặc không đánh giá được request, handler trả `RV_CONTINUE`. AdBlock nhận ngữ cảnh bên thứ nhất hoặc bên thứ ba từ `Sec-Fetch-Site` khi có. Khi thiếu header, cùng origin được tính là bên thứ nhất, còn trường hợp mơ hồ giữ ngữ cảnh chưa xác định. [Callback tài nguyên](src/cef_adapter/resource_request_handler.cpp) · [C API](include/secure_browser/browser.h)

Gọi `sb_sdk_adblock_set_enabled(sdk, 0)` để tắt lọc và giữ bộ rule đang nạp. Khi thay rule mà gặp lỗi đọc hoặc lỗi văn bản, SDK giữ bộ rule trước. Test callback và hai cách link SDK được cấu hình từ `src/cef_adapter/tests`, với `CMAKE_PREFIX_PATH` trỏ tới gói SDK browser đã cài và `CEF_ROOT` trỏ tới bản CEF dùng khi build.

`sb_sdk_adblock_get_stats()` trả trạng thái bật và bộ đếm request bị chặn của SDK instance. Bộ đếm bắt đầu từ 0 khi tạo instance và tăng mỗi khi AdBlock quyết định hủy request. Gói browser cài header C `<secure_browser/adblock.h>` cho các hàm gắn với SDK instance. Gói cũng cung cấp header `<secure_browser_adblock/adblock.h>` và target `SecureBrowser::adblock_static` hoặc `SecureBrowser::adblock_shared` để dùng bộ lọc độc lập. [C API của browser AdBlock](include/secure_browser/adblock.h) · [C API AdBlock độc lập](include/secure_browser_adblock/adblock.h)
