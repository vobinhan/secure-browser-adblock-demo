# Secure Browser SDK cho client

Gói browser này dành cho **Linux x86_64** và mang theo CEF **158.0.6** (Chromium **158.0.8127.89**). Gói gồm header C, thư viện tĩnh và động, CMake package, subprocess của SDK và tài nguyên Chromium. Bản này được build trên Ubuntu 24.04. Client build ứng dụng bằng CMake 3.24 trở lên với compiler C/C++. Trên Ubuntu, việc cấu hình CMake cần các tệp phát triển X11 từ gói `libx11-dev`. Cửa sổ browser cần phiên đồ họa Linux có các thư viện hệ thống tương ứng.

## Chạy ví dụ browser

Giải nén archive rồi đặt `SDK_ROOT` thành đường dẫn tuyệt đối tới thư mục vừa giải nén. Các lệnh sau chạy trên Linux có phiên desktop.

```bash
tar -xzf secure-browser-sdk-browser-1.1.0-linux-x86_64.tar.gz
SDK_ROOT="$PWD/secure-browser-sdk-browser-1.1.0-linux-x86_64"
EXAMPLE_DIR="$SDK_ROOT/share/SecureBrowser/examples/bundled_client"

cmake -S "$EXAMPLE_DIR" -B build/client \
  -DCMAKE_PREFIX_PATH="$SDK_ROOT"
cmake --build build/client

./build/client/browser_client \
  https://ads.example.test/ "$EXAMPLE_DIR/adblock.rules" "$PWD/build/client/profile"
```

Rule mẫu `block-domain ads.example.test` khớp URL ở trên. Browser hiển thị **Page blocked by AdBlock** và in thống kê khi đóng cửa sổ. Để thử URL được phép tải, đổi URL trong lệnh thành `https://example.com/`.

SDK giữ sandbox của Chromium khi chạy. Nếu Chromium báo lỗi cấu hình SUID helper, quản trị viên cần đặt `bin/chrome-sandbox` của **bản CEF đáng tin cậy** trong thư mục cài đặt do root quản lý, với chủ sở hữu `root:root` và quyền `4755` theo cấu hình Linux. [SUID sandbox của Chromium](https://github.com/chromium/chromium/blob/main/docs/linux/suid_sandbox_development.md)

## Link trong ứng dụng riêng

```cmake
find_package(SecureBrowser 1 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE SecureBrowser::shared)
```

Dùng `SecureBrowser::static` nếu ứng dụng chọn thư viện SDK tĩnh. CEF vẫn dùng runtime đi kèm trong cả hai trường hợp. Truyền `-DCMAKE_PREFIX_PATH="$SDK_ROOT"` khi cấu hình ứng dụng. Package tự tìm CEF trong `bin/` của gói qua vị trí tương đối. Khi phân phối ứng dụng, giữ bố cục `lib/` và `bin/`, đồng thời cấu hình đường dẫn tải thư viện của executable theo bố cục ứng dụng. CEF và subprocess cần giữ cùng các tài nguyên runtime trong `bin/`.

## Gọi C API

1. Gọi `sb_sdk_create(NULL, &sdk)` để tạo instance với AdBlock bật. Chọn `sb_adblock_load_rules()` cho bộ mặc định hoặc `sb_adblock_load_custom_rules()` cho bộ custom. SDK có một bộ rule đang hoạt động. Hàm nạp thành công thay toàn bộ bộ đó. File rule lỗi trả mã lỗi và số dòng nếu có, đồng thời giữ bộ đang dùng.
2. Điền `sb_runtime_config_t` với đường dẫn tuyệt đối tới `secure_browser_subprocess`, thư mục runtime `bin/`, thư mục `bin/locales/` và thư mục profile có quyền ghi. File CMake của ví dụ lấy đường dẫn helper từ `SecureBrowser::subprocess` và thư mục runtime từ `SecureBrowser_RUNTIME_DIR`.
3. Sao chép giá trị dòng lệnh cần dùng sau khi khởi tạo, như URL ban đầu. Khởi tạo CEF trên main thread và gọi `sb_runtime_poll()` định kỳ trong event loop của host. Khi runtime báo sẵn sàng, gọi hàm tạo browser tương ứng.

| Chế độ | Khởi tạo runtime | Tạo browser |
|---|---|---|
| Cửa sổ Chromium riêng | `sb_runtime_initialize_windowed()` | `sb_browser_create_window()` |
| Nhúng X11 | `sb_runtime_initialize_x11()` | `sb_browser_create_child()` với XID của cửa sổ cha |
| OSR | `sb_runtime_initialize()` | `sb_browser_create()` với viewport và callback frame |

4. Gọi `sb_browser_navigate()` để điều hướng. CEF tự chuyển request qua AdBlock. Host có thể gọi `sb_adblock_set_enabled()` để bật/tắt, `sb_browser_reload()` để kiểm tra lại trang hiện tại và `sb_adblock_get_stats()` để đọc bộ đếm cộng dồn. Nếu chỉ cần quyết định cho một URL, dùng `sb_adblock_check_request()` trực tiếp qua C API.
5. Khi kết thúc, gọi `sb_browser_close()` hoặc đóng cửa sổ CEF. Tiếp tục poll đến khi `sb_browser_is_closed()` báo đã đóng. Sau đó gọi `sb_browser_release()`, `sb_runtime_shutdown()` và `sb_sdk_destroy()` theo thứ tự.

Với OSR, sao chép buffer BGRA trong callback nếu cần giữ dữ liệu để vẽ sau. Với X11, giữ cửa sổ cha còn sống đến khi browser đã đóng. Xem hợp đồng đầy đủ trong `include/secure_browser/browser.h` và `include/secure_browser/adblock.h`. Thông tin bản CEF và giấy phép nằm trong `share/SecureBrowser/cef/`.
