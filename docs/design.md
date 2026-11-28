# Thiết kế luồng Secure Browser AdBlock

## Kiến trúc

```mermaid
flowchart TB
    UI["Qt · Thanh địa chỉ, AdBlock, bộ đếm"]
    CEF["CEF · Chromium"]
    Bridge["CEF request bridge"]
    API["Public C API"]
    Match["Đánh giá URL"]
    Rules["Bộ rules bất biến"]
    Stats["Bộ đếm atomic"]
    UI --> CEF
    CEF --> Bridge
    Bridge --> API
    UI -->|"Bật/tắt, nạp rules, đọc thống kê"| API
    API --> Match
    Match --> Rules
    Match --> Stats
    API --> Stats
```

| Thành phần | Mã nguồn | Trách nhiệm |
|---|---|---|
| Qt Window | `secure-browser-app/src/main.cpp` | Điều hướng, nhúng cửa sổ Chromium, reload, bật/tắt, hiển thị bộ đếm |
| CEF Bridge | `secure-browser-app/src/cef_bridge.cpp` | Ánh xạ request CEF sang C API và áp dụng quyết định |
| C API | `secure-browser-sdk/include/secure_browser/` | Handle SDK, status, ngữ cảnh request, rules, cấu hình, thống kê |
| AdBlock | `secure-browser-sdk/src/adblock.cpp` | Parse file, chuẩn hóa URL, so khớp rule, công bố bộ rule bất biến |
| Fixture | `secure-browser-app/demo/server.py` | Trang thử nghiệm và ba script với kết quả có thể quan sát |

## Khởi động và đóng app

```mermaid
sequenceDiagram
    participant P as Tiến trình
    participant Q as Qt UI
    participant C as CEF
    participant S as SDK
    P->>C: CefExecuteProcess
    alt Tiến trình con
        C-->>P: Mã thoát của renderer hoặc utility
    else Tiến trình chính
        P->>Q: Tạo QApplication
        P->>S: Tạo handle và nạp file rules
        P->>C: CefInitialize
        Q->>C: Bơm message loop bằng QTimer
        C-->>Q: Context sẵn sàng
        Q->>C: Tạo Chromium child window
        Q->>C: CloseBrowser khi đóng cửa sổ
        C-->>Q: OnBeforeClose
        Q-->>P: Kết thúc event loop
        P->>C: CefShutdown
        P->>S: Hủy handle SDK
    end
```

CEF UI thread dùng cùng main thread với Qt. QTimer bơm `CefDoMessageLoopWork()` mỗi 10 ms cho demo. Cửa sổ cha Qt tồn tại tới khi CEF trả `OnBeforeClose`. SDK tồn tại qua `CefShutdown` để các callback IO còn lại vẫn có handle hợp lệ.

## Xử lý request

```mermaid
sequenceDiagram
    participant C as Chromium
    participant B as CEF Bridge
    participant A as C API
    participant R as Bộ rules
    C->>B: OnBeforeResourceLoad
    B->>A: URL đích, initiator và loại tài nguyên
    alt AdBlock tắt
        A-->>B: ALLOW và tăng allowed
    else AdBlock bật
        A->>R: Đọc một phiên bản rules
        R-->>A: Khớp URL ngoại lệ, domain ngoại lệ hoặc domain chặn
        A-->>B: ALLOW hoặc BLOCK và tăng bộ đếm
    end
    alt BLOCK
        B-->>C: RV_CANCEL
    else ALLOW hoặc SDK trả lỗi
        B-->>C: RV_CONTINUE
    end
```

CEF gọi `OnBeforeResourceLoad` trên IO thread. Adapter giữ dữ liệu request trong phạm vi cuộc gọi và chỉ dùng C API. Qt tự đọc bộ đếm mỗi 200 ms trên UI thread. Các bộ đếm dùng atomic và biểu thị số lần đánh giá trong phiên. Hai giá trị có thể được đọc ở hai thời điểm sát nhau.

Thứ tự ở matcher là chuẩn hóa URL HTTP(S), xét ngoại lệ URL, xét ngoại lệ domain, xét domain chặn, rồi mặc định cho phép. Rule domain kiểm tra host chính xác và lần lượt tra suffix sau dấu chấm trong hash set. Quyết định demo dựa trên URL đích. Initiator và loại tài nguyên đã có trong ngữ cảnh để mở rộng chính sách.

## Nạp lại rules và bật/tắt

```mermaid
flowchart TB
    Load["Chọn file rules"] --> Parse["Đọc và parse bộ rules mới"]
    Parse --> Valid{"Hợp lệ?"}
    Valid -->|"Có"| Swap["Công bố bộ rules mới bằng atomic store"]
    Valid -->|"Lỗi"| Error["Báo lỗi và giữ bộ rules hiện tại"]
    Switch["Bật hoặc tắt AdBlock"] --> Flag["Ghi cờ atomic"]
    Swap --> Reload["Reload trang"]
    Flag --> Reload
```

Mỗi request giữ tham chiếu tới bộ rules mà nó đã đọc cho tới khi đánh giá xong. Request đọc sau khi công bố sẽ dùng bản mới. File được đọc một lần khi người dùng nạp rules. File lỗi cú pháp, không mở được hoặc lỗi I/O sẽ trả status về ứng dụng.

## Trang demo

| URL đích | Vai trò | AdBlock bật | AdBlock tắt |
|---|---|---|---|
| `http://127.0.0.1:8765/content.js` | Script cùng host với trang | Cho phép | Cho phép |
| `http://127.0.0.2:8765/banner.js` | Quảng cáo giả lập | Chặn theo domain | Cho phép |
| `http://127.0.0.2:8765/essential.js` | Script có ngoại lệ | Cho phép theo URL | Cho phép |

Tài liệu CEF tham chiếu [CefResourceRequestHandler](https://cef-builds.spotifycdn.com/docs/154.0/classCefResourceRequestHandler.html) và [CEF Automated Builds](https://cef-builds.spotifycdn.com/index.html).
