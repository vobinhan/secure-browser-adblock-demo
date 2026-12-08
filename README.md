# Secure Browser

Secure Browser SDK cung cấp C API cho Chromium qua CEF và bộ lọc AdBlock. [Secure Browser SDK](secure-browser-sdk/README.md) · [Thiết kế AdBlock](docs/adblock.md)

## Demo Qt đã lưu trên GitHub

Bản demo Qt nhúng Chromium bằng `SetAsChild()` được lưu tại commit `0104902`. [Mã nguồn App và hướng dẫn chạy](https://github.com/vobinhan/secure-browser-adblock-demo/tree/010490214520167d4d9e9b4d05124fb3bb1c12e2/secure-browser-app)

## Build và cài SDK

```bash
cmake -S secure-browser-sdk -B build/sdk -G Ninja
cmake --build build/sdk
cmake --install build/sdk --prefix "$PWD/build/sdk-install"
```

Package cung cấp `SecureBrowser::static` và `SecureBrowser::shared`. [Thiết kế và luồng xử lý AdBlock](docs/adblock.md) · [CMake SDK](secure-browser-sdk/CMakeLists.txt)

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
