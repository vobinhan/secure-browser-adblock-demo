# Demo Python

Cần Python 3 và bản Secure Browser SDK 1.1.0 đã cài trong `stage/` trên Linux x86_64. Chạy từ thư mục gốc repo.

```bash
python3 demo/python/main.py
```

Với SDK ở vị trí khác, truyền đường dẫn tuyệt đối tới gói đã cài.

```bash
SECURE_BROWSER_SDK_ROOT=/duong-dan/cai-sdk python3 demo/python/main.py
```

Kết quả mong đợi:

```text
SDK handle: OK | https://ads.example.test/banner.js -> BLOCK
```

Demo dùng `ctypes.CDLL` để nạp shared library. `sb_sdk_create()` ghi vào con trỏ handle thông qua `byref()`. Sau đó, `sb_adblock_check_request()` nhận handle và struct chứa URL. Kết quả `BLOCK` xác nhận SDK đã đọc URL và áp dụng rule mẫu. Demo kiểm tra policy API ở bước trước khi khởi tạo CEF. [Header C API](../../secure-browser-sdk/include/secure_browser/adblock.h)
