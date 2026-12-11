# Secure Browser SDK cho client

Gói browser này dành cho **Linux x86_64** và mang theo CEF **158.0.6** (Chromium **158.0.8127.89**). Gói gồm header C, thư viện tĩnh và động, CMake package, subprocess của SDK và tài nguyên Chromium. Bản này được build trên Ubuntu 24.04. Client build ứng dụng bằng CMake 3.24 trở lên với compiler C/C++. Trên Ubuntu, việc cấu hình CMake cần các tệp phát triển X11 từ gói `libx11-dev`. Cửa sổ browser cần phiên đồ họa Linux có các thư viện hệ thống tương ứng.

## Giải nén SDK

Giải nén archive rồi đặt `SDK_ROOT` thành đường dẫn tuyệt đối tới thư mục vừa giải nén. Dùng đường dẫn này khi configure ứng dụng tích hợp SDK.

```bash
tar -xzf secure-browser-sdk-browser-linux-x86_64.tar.gz
SDK_ROOT="$PWD/secure-browser-sdk-browser-linux-x86_64"
```

SDK giữ sandbox của Chromium khi chạy. Nếu Chromium báo lỗi cấu hình SUID helper, quản trị viên cần đặt `bin/chrome-sandbox` của **bản CEF đáng tin cậy** trong thư mục cài đặt do root quản lý, với chủ sở hữu `root:root` và quyền `4755` theo cấu hình Linux. [SUID sandbox của Chromium](https://github.com/chromium/chromium/blob/main/docs/linux/suid_sandbox_development.md)

Để dùng AdBlock trong browser, include `<secure_browser/adblock.h>`. Gọi `sb_sdk_adblock_load_rules(sdk, path)` với file rule cục bộ, kiểm tra `SB_OK` rồi gọi `sb_sdk_adblock_set_enabled(sdk, 1)`. Có thể gọi cả hai hàm trước khi khởi tạo CEF. AdBlock mặc định tắt. Gọi `sb_sdk_adblock_set_enabled(sdk, 0)` để tắt lọc trong khi giữ bộ rule.

Gọi `sb_sdk_adblock_get_request_stats(sdk, &stats)` với `sb_sdk_adblock_request_stats_t` để lấy trạng thái bật và hai bộ đếm `blocked_requests`, `allowed_requests` từ khi tạo SDK. Bộ đếm `allowed_requests` ghi nhận request được phép tiếp tục ở callback CEF, kể cả khi AdBlock tắt. Đổi trạng thái hoặc thay bộ rule giữ số đã đếm. Client đang dùng `sb_sdk_adblock_get_stats()` vẫn có thể đọc trạng thái và số request bị chặn qua kiểu dữ liệu cũ.

## Link trong ứng dụng riêng

```cmake
find_package(SecureBrowser 2.3 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE SecureBrowser::shared)
```

Dùng `SecureBrowser::static` nếu ứng dụng chọn thư viện SDK tĩnh. CEF vẫn dùng runtime đi kèm trong cả hai trường hợp. Truyền `-DCMAKE_PREFIX_PATH="$SDK_ROOT"` khi cấu hình ứng dụng. Package tự tìm CEF trong `bin/` của gói qua vị trí tương đối. Khi phân phối ứng dụng, giữ bố cục `lib/` và `bin/`, đồng thời cấu hình đường dẫn tải thư viện của executable theo bố cục ứng dụng. CEF và subprocess cần giữ cùng các tài nguyên runtime trong `bin/`.

### Dùng AdBlock độc lập

Include `<secure_browser_adblock/adblock.h>` để tạo handle riêng qua `sb_adblock_create()`, nạp rule và kiểm tra request bằng `sb_adblock_evaluate_request()`. Link `SecureBrowser::adblock_static` hoặc `SecureBrowser::adblock_shared` từ cùng CMake package. Hai target tương ứng với `libsecure_browser_adblock.a` và `libsecure_browser_adblock.so`, có thể đánh giá URL độc lập với browser.

## Gọi C API

1. Gọi `sb_sdk_create(NULL, &sdk)` để tạo instance.
2. Điền `sb_runtime_config_t` với đường dẫn tuyệt đối tới `secure_browser_subprocess`, thư mục runtime `bin/`, thư mục `bin/locales/` và thư mục profile có quyền ghi. CMake cung cấp đường dẫn helper qua `$<TARGET_FILE:SecureBrowser::subprocess>` và thư mục runtime qua `SecureBrowser_RUNTIME_DIR`.
3. Sao chép giá trị dòng lệnh cần dùng sau khi khởi tạo, như URL ban đầu. Khởi tạo CEF trên main thread và gọi `sb_runtime_poll()` định kỳ trong event loop của host. Khi runtime báo sẵn sàng, gọi hàm tạo browser tương ứng.

| Chế độ | Khởi tạo runtime | Tạo browser |
|---|---|---|
| Cửa sổ Chromium riêng | `sb_runtime_initialize_windowed()` | `sb_browser_create_window()` |
| Nhúng X11 | `sb_runtime_initialize_x11()` | `sb_browser_create_child()` với XID của cửa sổ cha |
| OSR | `sb_runtime_initialize()` | `sb_browser_create()` với viewport và callback frame |

4. Sau khi tạo browser, gọi `sb_browser_set_address_callback()` nếu host cần đồng bộ thanh địa chỉ với URL trang chính. Callback chạy trên thread UI và cho mượn URL UTF-8 trong thời gian gọi. Gọi `sb_browser_navigate()` để điều hướng hoặc `sb_browser_reload()` để tải lại trang hiện tại.
5. Khi kết thúc, gọi `sb_browser_close()` hoặc đóng cửa sổ CEF. Tiếp tục poll đến khi `sb_browser_is_closed()` báo đã đóng. Sau đó gọi `sb_browser_release()`, `sb_runtime_shutdown()` và `sb_sdk_destroy()` theo thứ tự.

Với OSR, sao chép buffer BGRA trong callback nếu cần giữ dữ liệu để vẽ sau. Với X11, giữ cửa sổ cha còn sống đến khi browser đã đóng. Xem hợp đồng trong `include/secure_browser/browser.h`. Thông tin bản CEF và giấy phép nằm trong `share/SecureBrowser/cef/`.
