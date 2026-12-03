# Secure Browser · Demo AdBlock

Demo trình duyệt desktop một tab trên Linux x86_64. Ứng dụng dùng Qt 6 và Chromium Embedded Framework (CEF). SDK có C API và build thành thư viện tĩnh lẫn động.

## 1. Chuẩn bị môi trường

Dùng Linux x86_64 với phiên X11 hoặc XWayland, GCC hỗ trợ C++20, CMake ≥ 3.24 và Qt ≥ 6.2. Ví dụ cài trên Ubuntu 24.04.

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev libx11-dev \
  libxkbcommon-dev libxcb-cursor0 libnss3 libnspr4 libgbm1 libasound2t64 \
  libgtk-3-0t64 libxcomposite1 libxdamage1 libxfixes3 libxrandr2 libxss1 \
  curl bzip2
```

Chạy các lệnh bên dưới từ thư mục chứa README này. Cần vài GB đĩa trống cho CEF và build.

## 2. Tải và tích hợp CEF

Script build tự lấy CEF khi build App. Có thể tải trước bằng lệnh sau.

```bash
CEF_ROOT="$(./scripts/fetch-cef-linux64.sh)"
printf '%s\n' "$CEF_ROOT"
```

Script tải bản **Linux 64-bit Minimal** `158.0.6+g23f1736+chromium-158.0.8127.89`, đối chiếu SHA-1 với chỉ mục phân phối CEF và giải nén vào `third_party/`. Để tải thủ công, vào [CEF Automated Builds](https://cef-builds.spotifycdn.com/index.html), tìm đúng phiên bản và mục Linux 64-bit → Minimal Distribution. Tải cả tệp `.sha1` hoặc dùng checksum `ec558d6b418d5e31c8ee630f53c3983128d1cbe0`, kiểm tra bằng `sha1sum`, giải nén bằng `tar -xjf` và đặt `CEF_ROOT` thành đường dẫn tuyệt đối tới thư mục chứa `include/`, `Release/`, `Resources/` và `cmake/`.

App dùng `find_package(CEF)`, build `libcef_dll_wrapper` từ source trong gói và liên kết với `Release/libcef.so`. CMake tạo symlink cho thư viện, ICU, file `.pak`, locales và các tệp runtime ngay cạnh executable. Giữ nguyên thư mục CEF đã giải nén khi chạy app. Dùng gói **Minimal** với cấu hình Release của hướng dẫn này.

## 3. Build và chạy

```bash
./scripts/build.sh all
./build/app/bin/secure_browser_demo
```

Hai script nhận một đối số `all`, `sdk` hoặc `app`. Kết quả của script build nằm trong `build/`.

| Đối số | `./scripts/build.sh` | `./scripts/clean.sh` |
|---|---|---|
| `all` | Build, cài SDK rồi build App | Xóa bản build của App, SDK và package SDK đã cài |
| `sdk` | Build thư viện tĩnh, thư viện động và cài package SDK | Dọn các thư mục SDK độc lập |
| `app` | Build App với package SDK đã cài | Dọn các thư mục App độc lập |

SDK được build vào `build/sdk/` và cài vào `build/sdk-install/`. Hãy chạy `./scripts/build.sh sdk` hoặc `./scripts/build.sh all` một lần trước khi dùng `./scripts/build.sh app`. App tìm package SDK qua `find_package(SecureBrowser)`.

`clean.sh all` dọn `build/` cùng các thư mục build cũ. Các chế độ clean riêng dọn phần tương ứng trong `build-script/` cũ và các thư mục CMake độc lập. `clean.sh app` dọn `build-app/`. `clean.sh sdk` dọn `build-sdk/`, `build-sdk-package/` và `stage/`. CEF đã tải trong `third_party/` dùng lại được sau khi clean.

Có thể đặt biến môi trường `CEF_ROOT` để dùng bản CEF đã giải nén, hoặc `CMAKE_BUILD_PARALLEL_LEVEL` để đặt số tác vụ build đồng thời.

App mở trang trống (`about:blank`). Nhập một địa chỉ HTTP(S) vào thanh địa chỉ hoặc chọn trang mở đầu bằng `--url`. Nút **AdBlock on/off** cập nhật SDK và tải lại trang. Chỉ số **Blocked this session** tích lũy theo phiên. Nút **Load rules** thay toàn bộ bộ lọc rồi tải lại trang. Rule lỗi hiện số dòng và bộ lọc đang dùng tiếp tục hoạt động. Có thể chọn file rules lúc mở app bằng `--rules`.

```bash
./build/app/bin/secure_browser_demo --url https://example.com --rules /path/to/rules.txt
```

Nếu runtime báo thiếu thư viện, dùng `ldd build/app/bin/secure_browser_demo` và `ldd build/app/bin/libcef.so` để kiểm tra. Nếu Chromium báo lỗi sandbox, chạy dưới tài khoản thường và kiểm tra quyền dùng user namespaces hoặc thiết lập helper `chrome-sandbox` theo hướng dẫn của môi trường triển khai. [Chromium Linux sandbox](https://chromium.googlesource.com/chromium/src/+/main/docs/linux/sandboxing.md)

### Chỉnh giao diện trong Qt Creator

Mở `CMakeLists.txt` ở gốc repo và bật `SB_BUILD_APP=ON` trong cấu hình CMake của Qt Creator. Đặt `CEF_ROOT` đến thư mục CEF đã giải nén. Trong cây project, mở `secure-browser-app/ui/mainwindow.ui` ở chế độ **Design**. Thanh điều hướng, các nút và nhãn nằm trong form. C++ nối sự kiện và gắn Chromium vào widget `browserView`. [Các bước cấu hình Qt Creator](docs/build-secure-browser-app.md#0-chọn-công-cụ-để-xây-dựng-ui-qt-6)

### Build trực tiếp bằng CMake

```bash
CEF_ROOT="$(./scripts/fetch-cef-linux64.sh)"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSB_BUILD_APP=ON -DCEF_ROOT="$CEF_ROOT"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

## 4. Kiểm thử

Để kiểm tra chặn một trang chính trên UI, tạo rule tạm cho `example.com` rồi mở trang đó. Nếu build trực tiếp bằng CMake, dùng đường dẫn executable từ thư mục build đã chọn.

```bash
rulesFile="$(mktemp)"
printf '%s\n' 'block-domain example.com' > "$rulesFile"
./build/app/bin/secure_browser_demo --rules "$rulesFile" --url https://example.com/
rm -f "$rulesFile"
```

1. Khi AdBlock bật, trình duyệt hiển thị **Page blocked by AdBlock**, terminal in `example.com BLOCKED` và **Blocked this session** tăng.
2. Tắt AdBlock. App tải lại trang, terminal in `example.com ALLOWED` và bộ đếm giữ nguyên. Nếu có kết nối Internet, trang thật sẽ tải.
3. Bật lại AdBlock. Trang bị chặn và bộ đếm tăng tiếp.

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
- Bộ rule mặc định dùng các hostname mẫu và được CMake chép cạnh executable lúc build. Cú pháp Adblock Plus/EasyList, bộ lọc giao diện, phân loại first-party/third-party, chính sách popup, tracker, cookie và script dành cho các giai đoạn sau. [Bộ rule mặc định](secure-browser-app/cef/sdk/adblock/adblock.rules)

Xem [Thiết kế luồng](docs/design.md) để theo dõi các bước khởi tạo, xử lý request, thay rule, cập nhật UI và đóng ứng dụng.

## Kết quả xác minh

Build SDK và app Qt/CEF đã thành công trên Linux x86_64. Ba bài CTest đã qua, gồm liên kết C API với thư viện tĩnh và động và xử lý đồng thời.
