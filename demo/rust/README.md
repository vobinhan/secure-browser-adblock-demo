# Demo Rust

Cần Rust và Cargo từ 1.75 trở lên trong `PATH`, cùng bản Secure Browser SDK 1.1.0 đã cài trong `stage/` trên Linux x86_64. Project dùng thư viện chuẩn của Rust. Chạy từ thư mục gốc repo.

```bash
cargo run --offline --manifest-path demo/rust/Cargo.toml
```

Với SDK ở vị trí khác, truyền đường dẫn tuyệt đối tới gói đã cài.

```bash
SECURE_BROWSER_SDK_ROOT=/duong-dan/cai-sdk \
  cargo run --offline --manifest-path demo/rust/Cargo.toml
```

Kết quả mong đợi:

```text
SDK handle: OK | https://ads.example.test/banner.js -> BLOCK
```

`build.rs` lấy `libsecure_browser.so` từ gói SDK và đặt đường dẫn tìm thư viện khi chạy. `extern "C"` khai báo các hàm SDK, còn `#[repr(C)]` giữ layout của struct request theo header C. Demo kiểm tra kết quả `BLOCK` cho URL đã gửi, rồi `Drop` gọi `sb_sdk_destroy()` để giải phóng handle. [Header C API](../../secure-browser-sdk/include/secure_browser/adblock.h)
