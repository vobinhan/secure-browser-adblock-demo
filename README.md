# Secure Browser

Secure Browser SDK 2.2 cung cấp C API cho Chromium qua CEF. [Secure Browser SDK](secure-browser-sdk/README.md) · [Qt client](secure-browser-client-qt/README.md)

## Demo Qt đã lưu trên GitHub

Bản demo Qt nhúng Chromium bằng `SetAsChild()` được lưu tại commit `0104902`. [Mã nguồn App và hướng dẫn chạy](https://github.com/vobinhan/secure-browser-adblock-demo/tree/010490214520167d4d9e9b4d05124fb3bb1c12e2/secure-browser-app)

## Build và cài SDK

```bash
cmake -S secure-browser-sdk -B build/sdk -G Ninja
cmake --build build/sdk
cmake --install build/sdk --prefix "$PWD/build/sdk-install"
```

Package cung cấp `SecureBrowser::static` và `SecureBrowser::shared`. [CMake SDK](secure-browser-sdk/CMakeLists.txt) · [Lệnh build](docs/build-commands.md)

## Tham chiếu tích hợp CEF

Bản Qt/CEF và AdBlock trước khi dựng lại App được lưu trong Git. [Bản tích hợp `982f72c`](https://github.com/vobinhan/secure-browser-adblock-demo/tree/982f72c93a93015c156df46d9cb731cbaec6f785) · [Thiết kế của bản trước](https://github.com/vobinhan/secure-browser-adblock-demo/blob/941a838e53cc6d5ba99714188c906747016d5148/docs/design.md)
