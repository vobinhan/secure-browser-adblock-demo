# Thiết kế AdBlock trong Secure Browser SDK

> Tài liệu lưu lại thiết kế và kiểm thử của SDK 1.x. SDK 2.0 đã gỡ AdBlock. Dùng [hướng dẫn build hiện tại](build-commands.md) và [bối cảnh dự án](../PROJECT_CONTEXT.md) khi làm việc với source hiện tại. [Mã nguồn SDK 1.x](https://github.com/vobinhan/secure-browser-adblock-demo/tree/54abf3320c8d6c0e0a1c55f82868f7b98f462d00).

`SecurityManager` sở hữu `AdBlockEngine` trong từng SDK instance. Host dùng C API để nạp rule, bật/tắt và đọc thống kê. Khi Chromium tải tài nguyên, CEF Adapter chuyển callback sang cùng engine. [Kiến trúc SDK](../req.md) · [SecurityManager](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/security/security_manager.h)

```mermaid
flowchart LR
    Host["Host"] -->|"Nạp rule, bật tắt, thống kê"| API["Public C API"]
    API --> Security["SecurityManager"]
    CEF["CEF / Chromium"] -->|"GetResourceRequestHandler()"| Client["CefAdapter"]
    Client -->|"Tạo handler"| Adapter["AdBlockRequestHandler"]
    CEF -->|"OnBeforeResourceLoad(request)"| Adapter
    Adapter -->|"getAdBlock().checkRequest(url)"| Engine["AdBlockEngine"]
    Security -.->|"Sở hữu"| Engine
    Engine -->|"Lấy snapshot"| Store["RuleStore"]
    Engine -->|"So khớp URL"| Matcher["Rule matcher"]
    Engine -->|"Ghi kết quả"| Stats["Bộ đếm atomic"]
    Engine -->|"ALLOW hoặc BLOCK"| Adapter
    Adapter -->|"Tiếp tục, hủy hoặc trả trang chặn nội bộ"| CEF
```

## Nạp và thay bộ rule

Ứng dụng chọn `sb_adblock_load_rules()` hoặc `sb_adblock_load_custom_rules()`. Qt client hiện gọi hàm mặc định với `easylist.rules`. Hai hàm dùng cùng parser và báo số dòng lỗi theo file đã truyền. Mỗi SDK instance có một bộ rule đang hoạt động. Khi file hợp lệ, SDK thay bộ đang hoạt động bằng snapshot mới. Request đã lấy snapshot trước đó giữ phiên bản đó đến khi đánh giá xong. File lỗi cú pháp trả `SB_ERROR_RULE`, lỗi I/O trả `SB_ERROR_IO`. [C API](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp) · [Parser](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp) · [RuleStore](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rules.h)

```mermaid
sequenceDiagram
    participant Host
    participant API as Public C API
    participant Engine as AdBlockEngine
    participant Parser as Rule Parser
    participant Store as RuleStore

    Host->>API: sb_adblock_load_rules() hoặc sb_adblock_load_custom_rules()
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

`GetResourceRequestHandler()` tạo handler cho request. CEF gọi `OnBeforeResourceLoad()` trên luồng I/O. Matcher kiểm tra bộ rule đang hoạt động theo thứ tự **ngoại lệ URL → ngoại lệ domain → domain chặn → tiền tố URL chặn**. Với URL không khớp rule hoặc khi tắt AdBlock, engine trả `ALLOW`. Engine tăng đúng một bộ đếm theo quyết định cuối cùng. [CEF Adapter](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp) · [Engine](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp) · [Matcher](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp)

Host có thể gọi `sb_adblock_set_enabled()` rồi yêu cầu tải lại trang. Bộ đếm cộng dồn trong suốt vòng đời SDK. Sau khi tắt AdBlock, `Blocked` giữ số đã đếm trước đó. Khi bật, `Blocked` tăng với các request mới khớp rule. `Allowed` tăng cho thấy request đã được engine đánh giá và được phép tải. [C API](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp)

```mermaid
sequenceDiagram
    participant CEF as CEF Chromium
    participant Adapter as CefAdapter
    participant Handler as AdBlockRequestHandler
    participant Security as SecurityManager
    participant Engine as AdBlockEngine
    participant Store as RuleStore
    participant Matcher as Rule matcher

    CEF->>Adapter: GetResourceRequestHandler()
    Adapter-->>CEF: Handler của request
    CEF->>Handler: OnBeforeResourceLoad(request)
    Handler->>Security: getAdBlock()
    Security-->>Handler: Engine của SDK instance
    Handler->>Engine: checkRequest(url)
    alt AdBlock bật
        Engine->>Store: getSnapshot()
        Store-->>Engine: Snapshot của bộ rule đang hoạt động
        Engine->>Matcher: matchRequest(snapshot, url)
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

Khi nạp rule, parser sắp xếp tiền tố URL và gộp các mục trùng hoặc đã được tiền tố cha bao phủ. Matcher dùng tìm kiếm nhị phân để tìm một tiền tố ứng viên. Phần xử lý này giảm số lần so sánh trên luồng I/O khi trang gửi nhiều request và bộ rule có nhiều tiền tố URL. CEF tạo handler theo request, còn các lượt đánh giá trong SDK dùng chung snapshot bất biến và cộng bộ đếm atomic của instance. [Parser](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp) · [Matcher](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp)

## Các quyết định thiết kế

- **Composition** cho phép SDK instance sở hữu `SecurityManager`, và manager sở hữu engine theo tính năng. Bản này chỉ tạo AdBlock.
- **Adapter** chuyển dữ liệu CEF thành kiểu SDK và ánh xạ kết quả trở lại hành động CEF.
- **Facade và opaque handle** giữ CEF và C++ ở tầng triển khai, còn host gọi các public header C.
- **Immutable snapshot và bộ đếm atomic** hỗ trợ đọc đồng thời với nạp rule và bật/tắt. Config và bộ đếm có phạm vi một SDK instance.

Khi bổ sung tính năng mới, đưa policy vào module riêng và nối từ callback tương ứng. Một request được nhiều engine đánh giá cần quy tắc kết hợp quyết định và thống kê ở tầng tích hợp.
