# Demo gọi Secure Browser SDK từ Python và Rust

Hai demo dùng shared library `libsecure_browser.so` của SDK 1.1.0 kèm CEF đã cài trong `stage/`. Mỗi demo tạo SDK handle, nạp [rule mẫu](adblock.rules), hỏi SDK quyết định cho một URL rồi giải phóng handle.

- [Demo Python dùng ctypes](python/README.md)
- [Demo Rust dùng C FFI](rust/README.md)

Nếu đã build SDK, chạy `./scripts/install-sdk.sh` từ thư mục gốc repo để tạo gói trong `stage/`. Với SDK cài ở vị trí khác, đặt `SECURE_BROWSER_SDK_ROOT` thành đường dẫn tuyệt đối tới thư mục chứa `lib/` và `bin/` của gói đã cài. [Lệnh build và cài đặt](../docs/build-commands.md)
