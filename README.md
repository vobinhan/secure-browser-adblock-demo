# Secure Browser · Demo AdBlock

Demo trình duyệt desktop một tab trên Linux x86_64. Ứng dụng dùng Qt 6 và Chromium Embedded Framework (CEF). SDK có C API và build thành thư viện tĩnh lẫn động. Trang demo chạy hoàn toàn trên loopback, nên có thể kiểm tra chặn quảng cáo và whitelist mà không phụ thuộc một website bên ngoài.

## 1. Chuẩn bị môi trường

Dùng Linux x86_64 với phiên X11 hoặc XWayland, GCC hỗ trợ C++20, CMake ≥ 3.24, Qt ≥ 6.2 và Python 3. Ví dụ trên Ubuntu 24.04:

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev libx11-dev \
  libxkbcommon-dev libxcb-cursor0 libnss3 libnspr4 libgbm1 libasound2t64 \
  libgtk-3-0t64 libxcomposite1 libxdamage1 libxfixes3 libxrandr2 libxss1 \
  curl bzip2 python3 xvfb xauth
```

Chạy các lệnh bên dưới từ thư mục chứa README này. Cần vài GB đĩa trống cho CEF và build.

## 2. Tải và tích hợp CEF

```bash
CEF_ROOT="$(./scripts/fetch-cef-linux64.sh)"
printf '%s\n' "$CEF_ROOT"
```

Script tải bản **Linux 64-bit Minimal** `158.0.6+g23f1736+chromium-158.0.8127.89`, đối chiếu SHA-1 với chỉ mục phân phối CEF và giải nén vào `third_party/`. Để tải thủ công, vào [CEF Automated Builds](https://cef-builds.spotifycdn.com/index.html), tìm đúng phiên bản và mục Linux 64-bit → Minimal Distribution. Tải cả tệp `.sha1` hoặc dùng checksum `ec558d6b418d5e31c8ee630f53c3983128d1cbe0`, kiểm tra bằng `sha1sum`, giải nén bằng `tar -xjf` và đặt `CEF_ROOT` thành đường dẫn tuyệt đối tới thư mục chứa `include/`, `Release/`, `Resources/` và `cmake/`.

App dùng `find_package(CEF)`, build `libcef_dll_wrapper` từ source trong gói và liên kết với `Release/libcef.so`. CMake tạo symlink cho thư viện, ICU, file `.pak`, locales và các tệp runtime ngay cạnh executable. Giữ nguyên thư mục CEF đã giải nén khi chạy app. Dùng gói **Minimal** với cấu hình Release của hướng dẫn này.

## 3. Build và chạy

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_APP=ON -DCEF_ROOT="$CEF_ROOT"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

Mở hai terminal từ cùng thư mục:

```bash
# Terminal 1
python3 secure-browser-app/demo/server.py
```

```bash
# Terminal 2
./build/bin/secure_browser_demo
```

Trang mặc định là `http://127.0.0.1:8765/`. Nút **AdBlock on/off** cập nhật SDK và tải lại trang. Chỉ số **Blocked this session** tích lũy theo phiên. Nút **Load rules** thay toàn bộ bộ lọc rồi tải lại trang. Rule lỗi hiện số dòng và bộ lọc đang dùng tiếp tục hoạt động. Có thể chọn trang và file rules lúc mở app:

```bash
./build/bin/secure_browser_demo --url https://example.com --rules /path/to/rules.txt
```

Nếu runtime báo thiếu thư viện, dùng `ldd build/bin/secure_browser_demo` và `ldd "$CEF_ROOT/Release/libcef.so"` để kiểm tra. Nếu Chromium báo lỗi sandbox, chạy dưới tài khoản thường và kiểm tra quyền dùng user namespaces hoặc thiết lập helper `chrome-sandbox` theo hướng dẫn của môi trường triển khai. Xem [Chromium Linux sandbox](https://chromium.googlesource.com/chromium/src/+/main/docs/linux/sandboxing.md).

## 4. Kiểm thử

| Thao tác | Script nội dung | Banner quảng cáo | Script ngoại lệ | Số lượt chặn |
|---|---|---|---|---|
| Mở trang với AdBlock bật | Tải | Bị chặn | Tải | 1 |
| Tắt AdBlock | Tải | Tải | Tải | Giữ ở 1 |
| Bật lại AdBlock | Tải | Bị chặn | Tải | Tăng lên 2 |

Đóng server từ bước chạy thủ công trước khi chạy smoke test vì cả hai dùng cổng 8765. Smoke test tự bật server, dùng trình duyệt CEF thật, đọc kết quả thực thi của cả ba script và kiểm tra bộ đếm sau mỗi lần đổi trạng thái.

```bash
# Chạy trong phiên desktop
python3 secure-browser-app/demo/smoke_test.py build/bin/secure_browser_demo

# Chạy headless với màn hình X11 ảo
xvfb-run -a python3 secure-browser-app/demo/smoke_test.py build/bin/secure_browser_demo
```

Trình duyệt giữ sandbox Chromium bật và tạo thư mục dữ liệu tạm riêng cho mỗi phiên.

### Build và test riêng SDK

```bash
cmake -S secure-browser-sdk -B build-sdk -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-sdk
ctest --test-dir build-sdk --output-on-failure
cmake --install build-sdk --prefix "$PWD/stage"
```

Các test C liên kết lần lượt với thư viện tĩnh và động. Chúng kiểm tra host/subdomain, ngoại lệ, bật/tắt, số đếm, URL nằm ngoài cú pháp hỗ trợ và việc giữ nguyên rules khi file mới lỗi. Test C++ chạy nhiều luồng đánh giá request trong khi thay bộ rule và đổi trạng thái AdBlock.

Để dùng SDK như một package độc lập, app hỗ trợ `-DCMAKE_PREFIX_PATH` trỏ tới SDK đã cài, cùng với `CEF_ROOT`:

```bash
cmake -S secure-browser-app -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCEF_ROOT="$CEF_ROOT" -DCMAKE_PREFIX_PATH="$PWD/stage"
cmake --build build-app
```

Package xuất hai target là `SecureBrowser::static` và `SecureBrowser::shared`. Hai thư mục nguồn có thể đưa vào hai repo khi cần tách SDK và app.

## 5. Viết rule

Mỗi dòng là một rule hoặc bình luận bắt đầu bằng `#`. Dòng trống được bỏ qua.

```text
block-domain 127.0.0.2
allow-url http://127.0.0.2:8765/essential.js
block-domain ads.example.test
allow-domain trusted.ads.example.test
```

- `block-domain` và `allow-domain` áp dụng cho hostname và các subdomain đúng ranh giới dấu chấm. Rule IPv4 khớp đúng địa chỉ.
- `allow-url` khớp URL đích HTTP(S), gồm scheme, host, port, đường dẫn và query. Scheme và hostname được chuẩn hóa chữ thường, port mặc định được lược bỏ, fragment của request được bỏ qua. Dùng URL dạng chuẩn mà Chromium gửi cho đường dẫn và query.
- Rule cho phép được ưu tiên. Khi SDK nhận URL ngoài phạm vi phân tích của demo, request được cho qua. SDK hỗ trợ hostname ASCII (gồm tên IDN đã chuyển sang punycode) và IPv4 dạng thập phân chuẩn.
- Bộ rules kèm theo dành cho fixture. Cú pháp Adblock Plus/EasyList, bộ lọc giao diện, phân loại first-party/third-party, chính sách popup, tracker, cookie và script dành cho các giai đoạn sau.

Xem [Thiết kế luồng](docs/design.md) để theo dõi các bước khởi tạo, xử lý request, thay rule, cập nhật UI và đóng ứng dụng.

## Kết quả xác minh

Build SDK và app Qt/CEF đã thành công trên Debian 13 x86_64. Ba bài CTest đã qua. Bộ rule đi kèm được kiểm tra cùng các endpoint HTTP loopback và cho đúng chuỗi bộ đếm 1 → 1 → 2. Bài smoke test qua Chromium dừng khi khởi tạo vì môi trường thực thi chặn tạo Unix-domain socket. Chạy lệnh smoke test ở mục 4 trên máy X11 có hỗ trợ Unix socket để xác minh từ request CEF tới UI.
