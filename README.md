# Secure Browser

App Qt gọi SDK qua C API. CEF vẽ website trong cửa sổ con native được nhúng bằng `SetAsChild()`. [Build và mở App trong Qt Creator](secure-browser-app/README.md) · [Secure Browser SDK](secure-browser-sdk/README.md) · [Thiết kế AdBlock](docs/adblock.md)

## Demo Qt đã lưu trên GitHub

Các lệnh dưới đây áp dụng cho bản demo Qt tại commit `941a838`. [Source và tài liệu của bản demo](https://github.com/vobinhan/secure-browser-adblock-demo/tree/941a838e53cc6d5ba99714188c906747016d5148)

Ứng dụng desktop dùng Qt 6 Widgets và nhúng Chromium qua CEF. App hỗ trợ nhập URL, Back, Forward và Reload. CEF chuyển request tới SDK AdBlock qua Public C API. [Thiết kế giao diện](https://github.com/vobinhan/secure-browser-adblock-demo/blob/941a838e53cc6d5ba99714188c906747016d5148/docs/designUI.md) · [Nhúng Chromium và điều hướng](https://github.com/vobinhan/secure-browser-adblock-demo/blob/941a838e53cc6d5ba99714188c906747016d5148/docs/embeddedUI.md) · [Tích hợp CEF với SDK](https://github.com/vobinhan/secure-browser-adblock-demo/blob/941a838e53cc6d5ba99714188c906747016d5148/docs/cef-sdk-intergration-bridge.md)

## Build và chạy giao diện

Cần Linux x86_64 qua X11 hoặc XWayland, CMake từ 3.24, Qt từ 6.2, Ninja và compiler C++20. Giải nén bộ CEF 158 Linux x86_64 minimal trong `third_party/` hoặc đặt `CEF_ROOT` theo hướng dẫn SDK. [Chuẩn bị CEF](secure-browser-sdk/README.md#build-và-cài-đặt)

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev qtcreator libx11-dev
cmake -S . -B build/desktop -G Ninja -DSB_BUILD_APP=ON
cmake --build build/desktop
./build/desktop/secure-browser-app/bin/secure_browser_demo
```

App mở `about:blank` theo mặc định. Dùng `--url https://example.com/` để mở trực tiếp một trang. Khi khởi động, App bật AdBlock và nạp `adblock.rules` cạnh executable. Dùng `--rules /duong-dan/rules.txt` để chọn bộ rule khác. Nút **AdBlock on/off** áp dụng trạng thái mới và tải lại trang. Thanh trạng thái hiển thị số request bị chặn và được phép trong phiên. [Điều khiển AdBlock trên Qt](https://github.com/vobinhan/secure-browser-adblock-demo/blob/941a838e53cc6d5ba99714188c906747016d5148/docs/on_Off_adblock.md) · [Kiểm tra AdBlock bằng HTTP loopback](https://github.com/vobinhan/secure-browser-adblock-demo/blob/941a838e53cc6d5ba99714188c906747016d5148/docs/cef-sdk-intergration-bridge.md#4-kiểm-tra-bằng-http-loopback)

Có thể mở `secure-browser-app/CMakeLists.txt` trong Qt Creator, chọn kit **Desktop Qt 6**, đặt `CEF_ROOT` và `CMAKE_PREFIX_PATH` đến SDK đã cài rồi mở `secure-browser-app/ui/mainwindow.ui` ở chế độ **Design**. [Cài đặt CEF và kiểm tra điều hướng](https://github.com/vobinhan/secure-browser-adblock-demo/blob/941a838e53cc6d5ba99714188c906747016d5148/docs/embeddedUI.md)

## Build và kiểm thử SDK

```bash
cmake -S secure-browser-sdk -B build/sdk -G Ninja -DSB_RUN_BROWSER_TEST=ON
cmake --build build/sdk
ctest --test-dir build/sdk --output-on-failure
cmake --install build/sdk --prefix "$PWD/build/sdk-install"
```

Package cung cấp `SecureBrowser::static` và `SecureBrowser::shared`. Các test kiểm tra C API, ngữ nghĩa của rule, xử lý đồng thời và browser OSR. [Thiết kế và luồng xử lý AdBlock](docs/adblock.md) · [CMake SDK](secure-browser-sdk/CMakeLists.txt)

## Viết rule cho SDK AdBlock

```text
block-domain 127.0.0.2
allow-url http://127.0.0.2:8765/essential.js
block-domain ads.example.test
allow-domain trusted.ads.example.test
```

- `block-domain` và `allow-domain` áp dụng cho hostname và subdomain đúng ranh giới dấu chấm. Rule IPv4 khớp đúng địa chỉ.
- `allow-url` khớp URL đích HTTP(S), gồm scheme, host, port, đường dẫn và query. Scheme và hostname được chuẩn hóa chữ thường, port mặc định được lược bỏ và fragment của request được bỏ qua.
- Ngoại lệ URL và domain được ưu tiên. URL ngoài cú pháp SDK hỗ trợ được cho qua. SDK nhận hostname ASCII, gồm IDN đã đổi sang punycode, và IPv4 dạng thập phân chuẩn.

## Tham chiếu tích hợp CEF

Bản Qt/CEF và AdBlock trước khi dựng lại App được lưu trong Git. [Bản tích hợp `982f72c`](https://github.com/vobinhan/secure-browser-adblock-demo/tree/982f72c93a93015c156df46d9cb731cbaec6f785) · [Thiết kế của bản trước](https://github.com/vobinhan/secure-browser-adblock-demo/blob/941a838e53cc6d5ba99714188c906747016d5148/docs/design.md)
