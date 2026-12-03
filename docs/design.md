# Thiết kế luồng Secure Browser AdBlock

## Sơ đồ PlantUML

[HLD tổng quan](architecture/overview-hld.pu) mô tả luồng giữa hai thành phần `secure-browser-sdk` và `secure-browser-app` trong workspace hiện tại. Mỗi file LLD chứa một class diagram và một sequence diagram.

| Thành phần | HLD | LLD |
|---|---|---|
| SDK | [Kiến trúc SDK](architecture/sdk/hld.puml) | [Vòng đời instance](architecture/sdk/lifecycle.puml), [nạp rule](architecture/sdk/rule-loading.puml), [đánh giá request](architecture/sdk/request-matching.puml), [bật/tắt và thống kê](architecture/sdk/adblock-state.puml) |
| App | [Kiến trúc app](architecture/app/hld.pu) | [Khởi động và đóng](architecture/app/lifecycle.puml), [điều hướng, resize và popup](architecture/app/navigation.puml), [adapter request](architecture/app/request-filtering.puml), [điều khiển AdBlock](architecture/app/adblock-controls.puml) |

Chạy PlantUML từ thư mục gốc để render cả bộ sơ đồ.

```bash
plantuml -tsvg "docs/architecture/**/*.puml" \
  docs/architecture/overview-hld.pu docs/architecture/app/hld.pu
```

## Kiến trúc

```mermaid
flowchart TB
    UI["Qt · Thanh địa chỉ, AdBlock, bộ đếm"]
    Session["BrowserSession"]
    CEF["CEF · Chromium"]
    Bridge["CEF request bridge"]
    AdBlock["cef/sdk · sdk::AdBlock"]
    API["Public C API"]
    Match["Đánh giá URL"]
    Rules["Bộ rules bất biến"]
    Stats["Bộ đếm atomic"]
    UI --> Session
    Session --> CEF
    CEF --> Bridge
    Bridge --> AdBlock
    UI -->|"Bật/tắt, nạp rules, đọc thống kê"| AdBlock
    AdBlock --> API
    API --> Match
    Match --> Rules
    Match --> Stats
    API --> Stats
```

| Thành phần | Mã nguồn | Trách nhiệm |
|---|---|---|
| Điểm vào App | [main.cpp](../secure-browser-app/ui/main.cpp) | Khởi tạo Qt, SDK và CEF. Bơm message loop và shutdown. |
| Form Qt | [mainwindow.ui](../secure-browser-app/ui/mainwindow.ui) | Bố cục cửa sổ, thanh điều hướng, vùng chứa Chromium và các nhãn |
| Qt Window | [mainwindow.cpp](../secure-browser-app/ui/mainwindow.cpp) | Nối sự kiện, chuyển lệnh điều hướng, nạp rule, bật/tắt AdBlock và cập nhật bộ đếm |
| Browser Manager | [browser_session.cpp](../secure-browser-app/cef/browser/browser_session.cpp) | Sở hữu client và browser của phiên, nhúng cửa sổ con X11, điều hướng, resize và đóng Chromium |
| CEF runtime | [cef_runtime.cpp](../secure-browser-app/cef/runtime/cef_runtime.cpp) | Cấu hình tài nguyên và profile, khởi tạo CEF, báo khi context sẵn sàng |
| Module CMake CEF | [cef.cmake](../secure-browser-app/cmake/cef.cmake) | Tìm gói CEF, build wrapper và liên kết tài nguyên runtime |
| CEF client | [browser_client.cpp](../secure-browser-app/cef/client/browser_client.cpp) | Callback vòng đời, địa chỉ, lỗi tải trang và popup |
| CEF request adapter | [cef_request_adapter.cpp](../secure-browser-app/cef/integration/cef_request_adapter.cpp) | Trích dữ liệu từ CEF, gọi adapter AdBlock, ghi log host và áp dụng quyết định |
| SDK session | [session.cpp](../secure-browser-app/cef/sdk/session.cpp) | Sở hữu handle và khởi tạo adapter tính năng trong App |
| Adapter AdBlock | [adblock.cpp](../secure-browser-app/cef/sdk/adblock/adblock.cpp) | Chuyển dữ liệu sang kiểu C API và cung cấp thao tác nạp rule, bật/tắt, đọc bộ đếm, kiểm tra request |
| C API | [Public headers](../secure-browser-sdk/include/secure_browser), [API implementation](../secure-browser-sdk/src/api) | Khai báo ABI, kiểm tra tham số, ánh xạ exception thành mã lỗi |
| SDK instance | [sdk_instance.h](../secure-browser-sdk/src/sdk_instance.h) | Định nghĩa riêng của opaque handle, sở hữu AdBlock engine |
| AdBlock engine | [engine.cpp](../secure-browser-sdk/src/adblock/engine.cpp) | Điều phối nạp rule, đánh giá request, bật/tắt và thống kê |
| Rules và URL | [Thư mục AdBlock](../secure-browser-sdk/src/adblock) | Parser kiểm tra file, matcher đánh giá URL, store công bố snapshot. Parser và matcher dùng chung mã chuẩn hóa URL. |

Trong App, `cef/browser/` quản lý phiên Chromium và dùng `cef/client/` để đăng ký callback CEF. Client lấy request handler từ `cef/integration/`. Lớp tích hợp chuyển dữ liệu CEF sang adapter tính năng trong `cef/sdk/`, nơi gọi Public C API. `cef/runtime/` khởi tạo môi trường CEF cho các phiên browser.

## Khởi động và đóng app

```mermaid
sequenceDiagram
    participant P as Tiến trình
    participant Q as Qt UI
    participant B as BrowserSession
    participant C as CEF
    participant A as SDK session và adapter
    participant S as SDK
    P->>C: CefExecuteProcess
    alt Tiến trình con
        C-->>P: Mã thoát của renderer hoặc utility
    else Tiến trình chính
        P->>Q: Tạo QApplication
        P->>A: Tạo session và nạp file rules
        A->>S: sb_sdk_create và sb_adblock_load_rules
        P->>C: CefInitialize
        Q->>C: Bơm message loop bằng QTimer
        C-->>Q: Context sẵn sàng
        Q->>B: Truyền native handle và kích thước
        B->>C: Tạo Chromium child window
        Q->>B: requestClose khi đóng cửa sổ
        B->>C: CloseBrowser
        C-->>B: OnBeforeClose qua BrowserClient
        B-->>Q: Callback onClosed
        Q-->>P: Kết thúc event loop
        P->>C: CefShutdown
        P->>A: Hủy session
        A->>S: sb_sdk_destroy
    end
```

CEF UI thread dùng cùng main thread với Qt. QTimer bơm `CefDoMessageLoopWork()` mỗi 10 ms cho demo. Cửa sổ cha Qt tồn tại tới khi CEF trả `OnBeforeClose`. SDK tồn tại qua `CefShutdown` để các callback IO còn lại vẫn có handle hợp lệ.

## Xử lý request

```mermaid
sequenceDiagram
    participant C as Chromium
    participant B as CEF Bridge
    participant D as sdk::AdBlock
    participant A as C API
    participant R as Bộ rules
    C->>B: OnBeforeResourceLoad
    B->>D: isRequestBlocked(URL đích, initiator, loại tài nguyên)
    D->>A: sb_adblock_check_request
    alt AdBlock tắt
        A-->>D: ALLOW và tăng allowed
    else AdBlock bật
        A->>R: Đọc một phiên bản rules
        R-->>A: Khớp URL ngoại lệ, domain ngoại lệ hoặc domain chặn
        A-->>D: ALLOW hoặc BLOCK và tăng bộ đếm
    end
    D-->>B: Kết quả chặn
    alt BLOCK trang chính
        B-->>C: Trả trang thông báo 403 nội bộ
    else BLOCK tài nguyên hoặc iframe
        B-->>C: RV_CANCEL
    else ALLOW hoặc SDK trả lỗi
        B-->>C: RV_CONTINUE
    end
```

CEF gọi `OnBeforeResourceLoad` trên IO thread. Request bridge giữ dữ liệu đủ lâu để `sdk::AdBlock` gọi C API. Qt đọc số lượt chặn qua cùng adapter mỗi 200 ms trên UI thread. Các bộ đếm dùng atomic và biểu thị số lần đánh giá trong phiên.

Thứ tự ở matcher là chuẩn hóa URL HTTP(S), xét ngoại lệ URL, xét ngoại lệ domain, xét domain chặn, rồi mặc định cho phép. Rule domain kiểm tra host chính xác và lần lượt tra suffix sau dấu chấm trong hash set. Quyết định demo dựa trên URL đích. Initiator và loại tài nguyên đã có trong ngữ cảnh để mở rộng chính sách.

URL nằm ngoài cú pháp SDK hỗ trợ được cho phép. Request được đánh giá thành công tăng đúng một bộ đếm, kể cả request đi qua khi AdBlock tắt. Nếu C API trả lỗi khi kiểm tra request, adapter cho phép request tiếp tục. Log terminal in host và quyết định của từng request có liên kết với browser.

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

## Kiểm tra trên UI

App khởi động với `about:blank` hoặc URL chỉ định qua `--url`. Để kiểm tra luồng tích hợp, nạp rule thử nghiệm và đối chiếu trang được hiển thị, log host và bộ đếm sau mỗi lần bật hoặc tắt AdBlock. [Các bước thử trên UI](../README.md#4-kiểm-thử)

Tài liệu CEF tham chiếu [CefResourceRequestHandler](https://cef-builds.spotifycdn.com/docs/154.0/classCefResourceRequestHandler.html) và [CEF Automated Builds](https://cef-builds.spotifycdn.com/index.html).

## Điểm tích hợp Popup Blocker

1. Khai báo API popup trong public header mới, kiểm tra tham số tại `src/api` và đặt policy trong module `src/popup` của SDK. Instance có thể sở hữu module trực tiếp. Dùng API cấu hình riêng để giữ layout của `sb_sdk_config_t`. [Public headers](../secure-browser-sdk/include/secure_browser) · [SDK instance](../secure-browser-sdk/src/sdk_instance.h)
2. Thêm adapter gọi C API trong `cef/sdk/popup/` theo mẫu `cef/sdk/adblock/`. Tạo adapter trong `sdk::Session` và truyền tham chiếu cho callback cần dùng. Session dùng một handle cho các tính năng và sống đến sau `CefShutdown()`. [Adapter AdBlock](../secure-browser-app/cef/sdk/adblock/adblock.cpp) · [SDK session](../secure-browser-app/cef/sdk/session.h)
3. Nối `BrowserClient::OnBeforePopup()` trong `cef/client/` với adapter popup trong `cef/integration/`. Thu thập URL frame nguồn, URL đích, cờ thao tác người dùng và kiểu mở cửa sổ, rồi ánh xạ kết quả SDK sang hành động CEF. Callback hiện tại hủy popup để giữ vòng đời của demo một cửa sổ. [CEF callback](../secure-browser-app/cef/client/browser_client.cpp)
4. Kiểm tra policy qua C API trên thư viện tĩnh và động với popup từ thao tác người dùng, popup tự động và input thiếu. Khi kiểm tra luồng tích hợp, dùng trang có hành vi mở popup đã biết để đối chiếu hành động của CEF. [Mẫu test C API](../secure-browser-sdk/tests/adblock_test.c)
