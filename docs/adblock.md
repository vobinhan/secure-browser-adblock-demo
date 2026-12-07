# Thiết kế AdBlock trong Secure Browser SDK

`SecurityManager` sở hữu `AdBlockEngine` trong từng SDK instance. Host dùng C API để nạp rule, bật/tắt và đọc thống kê. Khi Chromium tải tài nguyên, CEF Adapter chuyển callback sang cùng engine. [Kiến trúc SDK](../req.md) · [SecurityManager](../secure-browser-sdk/src/security/security_manager.h)

```mermaid
flowchart LR
    Host["Host"] -->|"Nạp rule, bật tắt, thống kê"| API["Public C API"]
    API --> Security["SecurityManager"]
    CEF["CEF / Chromium"] -->|"GetResourceRequestHandler()"| Client["CefAdapter"]
    Client -->|"Tạo handler"| Adapter["AdBlockRequestHandler"]
    CEF -->|"OnBeforeResourceLoad(request)"| Adapter
    Adapter -->|"getAdBlock().checkRequest(sb_request_t)"| Engine["AdBlockEngine"]
    Security -.->|"Sở hữu"| Engine
    Engine -->|"Lấy snapshot"| Store["RuleStore"]
    Engine -->|"So khớp URL"| Matcher["Rule matcher"]
    Engine -->|"Ghi kết quả"| Stats["Bộ đếm atomic"]
    Engine -->|"ALLOW hoặc BLOCK"| Adapter
    Adapter -->|"Tiếp tục, hủy hoặc trả trang chặn nội bộ"| CEF
```

## Nạp và thay bộ rule

`sb_adblock_load_rules()` kiểm tra tham số và đặt số dòng lỗi ban đầu là `0`. Parser đọc file thành một `RuleSet` riêng. Engine công bố snapshot mới sau khi đọc và kiểm tra toàn bộ file. Request đã lấy snapshot cũ giữ được phiên bản đó đến khi đánh giá xong. File lỗi cú pháp trả `SB_ERROR_RULE` cùng số dòng. Lỗi I/O trả `SB_ERROR_IO`. Cả hai trường hợp tiếp tục dùng bộ rule hiện hành. [C API](../secure-browser-sdk/src/api/adblock_api.cpp) · [Parser](../secure-browser-sdk/src/adblock/rule_parser.cpp) · [RuleStore](../secure-browser-sdk/src/adblock/rules.h)

```mermaid
sequenceDiagram
    participant Host
    participant API as Public C API
    participant Engine as AdBlockEngine
    participant Parser as Rule Parser
    participant Store as RuleStore

    Host->>API: sb_adblock_load_rules(handle, path, lineError)
    API->>Engine: loadRules(path, lineError)
    Engine->>Parser: parseRuleFile(path, lineError, next)
    alt File hợp lệ
        Parser-->>Engine: SB_OK và snapshot mới
        Engine->>Store: publishSnapshot(next)
        Engine-->>API: SB_OK
    else Lỗi cú pháp hoặc I/O
        Parser-->>Engine: SB_ERROR_RULE hoặc SB_ERROR_IO
        Engine-->>API: Mã lỗi và số dòng nếu có
    end
    API-->>Host: Status
```

## Đánh giá request

`GetResourceRequestHandler()` tạo handler cho request. CEF gọi `OnBeforeResourceLoad()` trên luồng I/O. Handler lấy URL đích, initiator và loại tài nguyên, rồi chuyển thành `sb_request_t`. Matcher hiện dùng URL đích và xét theo thứ tự **ngoại lệ URL → ngoại lệ domain → domain chặn → tiền tố URL chặn → cho phép mặc định**. Khi tắt AdBlock, engine cho phép request và tăng `allowed`. Khi bật, engine tăng đúng một bộ đếm theo quyết định. [CEF Adapter](../secure-browser-sdk/src/browser/cef_adapter.cpp) · [Engine](../secure-browser-sdk/src/adblock/engine.cpp) · [Matcher](../secure-browser-sdk/src/adblock/rule_matcher.cpp)

`MainWindow` gọi `sb_adblock_set_enabled()` rồi yêu cầu tải lại trang. Bộ đếm cộng dồn trong suốt vòng đời SDK. Sau khi tắt AdBlock, `Blocked` giữ số đã đếm trước đó. Khi bật, `Blocked` tăng với các request mới khớp rule. `Allowed` tăng cho thấy request đã được engine đánh giá và được phép tải. [Luồng nút bật/tắt](../secure-browser-app/ui/mainwindow.cpp) · [C API](../secure-browser-sdk/src/api/adblock_api.cpp)

```mermaid
sequenceDiagram
    participant CEF as CEF Chromium
    participant Adapter as CefAdapter
    participant Handler as AdBlockRequestHandler
    participant Security as SecurityManager
    participant Engine as AdBlockEngine
    participant Store as RuleStore
    participant Matcher as Rule matcher

    CEF->>Adapter: GetResourceRequestHandler(initiator)
    Adapter-->>CEF: Handler của request
    CEF->>Handler: OnBeforeResourceLoad(request)
    Handler->>Security: getAdBlock()
    Security-->>Handler: Engine của SDK instance
    Handler->>Engine: checkRequest(sb_request_t)
    alt AdBlock bật
        Engine->>Store: getSnapshot()
        Store-->>Engine: shared_ptr tới bộ rule bất biến
        Engine->>Matcher: matchRequest(snapshot, request)
        Matcher-->>Engine: ALLOW hoặc BLOCK
    else AdBlock tắt
        Engine->>Engine: ALLOW
    end
    Engine->>Engine: Tăng allowed hoặc blocked
    Engine-->>Handler: Quyết định
    alt BLOCK tài liệu chính
        Handler-->>CEF: RV_CONTINUE
        CEF->>Handler: GetResourceHandler()
        Handler-->>CEF: Phản hồi HTML 403 nội bộ
    else BLOCK tài nguyên phụ
        Handler-->>CEF: RV_CANCEL
    else ALLOW
        Handler-->>CEF: RV_CONTINUE
    end
```

Khi chặn tài liệu chính, SDK trả phản hồi HTML `403` nội bộ để Chromium hiển thị **Page blocked by AdBlock** ngay tại URL đó. CEF lấy phản hồi trong bộ nhớ, nên server đích không nhận request. Khi chặn tài nguyên phụ, CEF hủy request bằng `RV_CANCEL`. Lỗi khi tạo handler hoặc đánh giá request giữ đường tải bình thường. Nếu đã quyết định chặn nhưng không tạo được trang thông báo, CEF hủy request. C API `sb_adblock_check_request()` cũng cho phép kiểm thử cùng engine mà không cần khởi động Chromium.

Ví dụ rule thử nghiệm

```text
block-domain ads.example.test
allow-domain trusted.ads.example.test
allow-url https://ads.example.test/essential.js
block-url-prefix https://cdn.example.test/assets/ads/
```

Với bộ rule trên, `ads.example.test/banner.js` bị chặn, `trusted.ads.example.test/app.js` và URL chính xác `https://ads.example.test/essential.js` được phép. Rule domain xét hostname và subdomain theo ranh giới dấu chấm. Rule URL xét cả scheme, port, đường dẫn và query sau khi chuẩn hóa.

`block-url-prefix` nhận URL HTTP hoặc HTTPS đầy đủ kết thúc bằng `/`. Rule được so với tiền tố của URL đã chuẩn hóa và áp dụng cho mọi query dưới thư mục đó. Ví dụ `https://cdn.example.test/assets/ads/banner.js?v=1` bị chặn, còn `https://cdn.example.test/assets/news/main.js` vẫn tải. `allow-url` và `allow-domain` có ưu tiên cao hơn.

## Các quyết định thiết kế

- **Composition** cho phép SDK instance sở hữu `SecurityManager`, và manager sở hữu engine theo tính năng. Bản này chỉ tạo AdBlock.
- **Adapter** chuyển dữ liệu CEF thành kiểu SDK và ánh xạ kết quả trở lại hành động CEF.
- **Facade và opaque handle** giữ CEF và C++ ở tầng triển khai, còn host gọi các public header C.
- **Immutable snapshot và bộ đếm atomic** hỗ trợ đọc đồng thời với nạp rule và bật/tắt. Config và bộ đếm có phạm vi một SDK instance.

Khi bổ sung tính năng mới, đưa policy vào module riêng và nối từ callback tương ứng. Một request được nhiều engine đánh giá cần quy tắc kết hợp quyết định và thống kê ở tầng tích hợp.
