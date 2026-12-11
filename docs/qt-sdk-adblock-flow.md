# Luồng Qt, Secure Browser SDK và AdBlock

Tài liệu mô tả bản SDK browser 2.4 và Qt client ở revision `58dd1a398b8e78a019c4ccca75d40975ceeb705a`. **Khi AdBlock tắt, `Blocked requests` giữ tổng đã đếm. Request mới đi qua callback trong trạng thái tắt được cộng vào `Allowed requests`.** Cả hai bộ đếm sống theo SDK instance. [Bộ đếm trong SDK](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L51)

## 1. Qt sử dụng SDK và nhúng Chromium

Qt client liên kết với `SecureBrowser::shared` từ CMake package đã cài. `main()` sở hữu `sb_sdk_t` bằng `std::unique_ptr` với deleter `sb_sdk_destroy`. `MainWindow` mượn SDK handle và giữ browser handle trong `m_browser`. CEF nằm bên trong SDK. Qt chuyển XID của `browserView` qua C API để Chromium tạo và vẽ trực tiếp vào cửa sổ con X11. [CMake client](../secure-browser-client-qt/CMakeLists.txt#L11) · [Khởi tạo SDK trong main](../secure-browser-client-qt/ui/main.cpp#L49) · [Tạo cửa sổ con](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L62)

```mermaid
sequenceDiagram
    participant Main as Qt main()
    participant UI as MainWindow
    participant API as SDK Public C API
    participant SDK as CefRuntime và BrowserManager
    participant CEF as CEF / Chromium

    Main->>API: sb_sdk_create(nullptr, &handle)
    API-->>Main: SDK handle
    Main->>API: sb_sdk_adblock_load_rules(sdk, path)
    opt Có --adblock-rules và file hợp lệ
        Main->>API: sb_sdk_adblock_set_enabled(sdk, 1)
    end
    Main->>API: sb_runtime_initialize_x11(sdk, config)
    API->>SDK: CefRuntime::initialize()
    SDK->>CEF: CefInitialize(..., RuntimeApp)
    Main->>UI: Tạo MainWindow và vào app.exec()
    loop Timer runtime với khoảng lặp 10 ms
        UI->>API: sb_runtime_poll()
        API->>SDK: CefRuntime::poll()
        SDK->>CEF: CefDoMessageLoopWork()
        SDK-->>UI: Trạng thái sẵn sàng của CEF
    end
    UI->>API: sb_browser_create_child(..., browserView.winId(), &m_browser)
    API->>SDK: BrowserManager::createChild()
    SDK->>CEF: SetAsChild() và CreateBrowserSync(..., CefAdapter)
    API-->>UI: Browser handle
    UI->>API: sb_browser_set_address_callback(..., onAddressChange, this)
    UI->>UI: Bật thanh điều hướng
    UI->>API: sb_browser_navigate(), go_back(), go_forward() hoặc reload()
    API->>CEF: Điều hướng trên CefBrowser
    CEF-->>UI: Vẽ web trong cửa sổ con X11
```

`RuntimeApp::OnContextInitialized()` đánh dấu CEF sẵn sàng. Qt chỉ tạo browser sau khi poll nhận được trạng thái này. Khi đóng, Qt gọi `sb_browser_close()`, tiếp tục poll đến khi `sb_browser_is_closed()` báo đã đóng, rồi gọi `sb_browser_release()` và `sb_runtime_shutdown()`. SDK handle được hủy khi `main()` kết thúc. [CEF runtime](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L13) · [Tạo và đóng browser từ Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L211) · [Sequence cập nhật thanh địa chỉ](qt-address-bar-flow.md)

## 2. Người dùng bật hoặc tắt AdBlock

Mặc định, Qt nạp `adblock.rules` cạnh executable và AdBlock bắt đầu ở trạng thái tắt. Nếu dùng `--adblock-rules <path>`, Qt chọn file đó và bật AdBlock sau khi nạp thành công. File mặc định bị lỗi làm công tắc bị vô hiệu hóa. File custom bị lỗi làm app thoát với thông báo lỗi. [Chọn và nạp file khi khởi động](../secure-browser-client-qt/ui/main.cpp#L56) · [Khởi tạo công tắc](../secure-browser-client-qt/ui/mainwindow.cpp#L59)

```mermaid
sequenceDiagram
    actor User as Người dùng
    participant UI as AdBlockSwitch và MainWindow
    participant API as Browser AdBlock C API
    participant Security as SecurityManagerAdapter
    participant CEF as CEF / Chromium

    User->>UI: Gạt công tắc ON hoặc OFF
    UI->>UI: QCheckBox::toggled(bool) gọi setAdBlockEnabled()
    UI->>API: sb_sdk_adblock_set_enabled(sdk, 1 hoặc 0)
    API->>Security: setAdBlockEnabled(isEnabled)
    Security->>Security: m_isAdBlockEnabled.store(isEnabled)
    API-->>UI: SB_OK
    UI->>UI: refreshAdBlockStats() đồng bộ công tắc và số đã đếm
    opt Có browser đang mở
        UI->>API: sb_browser_reload(sdk, browser)
        API->>CEF: ReloadIgnoreCache()
    end
```

Đổi công tắc chỉ ghi cờ bật/tắt trong SDK. Bộ rule vẫn ở trong bộ nhớ. Qt đọc lại trạng thái ngay sau lời gọi, kể cả khi lời gọi lỗi. Nếu SDK báo lỗi đổi trạng thái, Qt hiển thị thông báo và bỏ qua bước tải lại trang. Khi đã đổi thành công, trang tải lại để các request mới được xử lý theo cờ vừa ghi. [Xử lý công tắc trong Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L153) · [C API bật/tắt](../secure-browser-sdk/src/api/browser_adblock_api.cpp#L27) · [C API tải lại trang](../secure-browser-sdk/src/api/browser_api.cpp#L195)

## 3. CEF gọi callback và AdBlock xử lý request

Khi tạo browser, SDK truyền `CefAdapter` dưới vai trò `CefClient` cho CEF. CEF lấy `CefRequestHandler` từ `GetRequestHandler()`. Với request tài nguyên được đưa vào luồng này, CEF gọi `CefAdapter::GetResourceRequestHandler()` trước khi tải. Adapter tạo một `ResourceRequestHandler` cho request và truyền vào cùng `SecurityManagerAdapter` của SDK instance. CEF gọi `OnBeforeResourceLoad()` trên luồng I/O. Callback trả quyết định đồng bộ qua `RV_CANCEL` hoặc `RV_CONTINUE`. [Đăng ký các handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.h#L13) · [Tạo handler cho request](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L12) · [Callback tài nguyên](../secure-browser-sdk/src/cef_adapter/resource_request_handler.cpp#L52)

```mermaid
sequenceDiagram
    participant CEF as CEF / Chromium
    participant Adapter as CefAdapter
    participant Handler as ResourceRequestHandler
    participant Security as SecurityManagerAdapter
    participant Rules as Snapshot và AdBlockMatcher

    CEF->>Adapter: GetRequestHandler()
    Adapter-->>CEF: CefAdapter làm CefRequestHandler
    CEF->>Adapter: GetResourceRequestHandler(request, initiator)
    Adapter->>Handler: Tạo handler và chia sẻ SecurityManagerAdapter
    Adapter-->>CEF: Handler cho request này
    CEF->>Handler: OnBeforeResourceLoad(request)
    alt Request hợp lệ và AdBlock đang OFF
        Handler->>Security: recordAllowedRequest()
        Handler-->>CEF: RV_CONTINUE
    else Request hợp lệ và AdBlock đang ON
        Handler->>Handler: Đọc URL, loại tài nguyên và ngữ cảnh party
        Handler->>Security: checkResourceRequest(resource)
        Security->>Security: Đọc lại cờ bật/tắt
        opt AdBlock vẫn bật và có URL
            Security->>Rules: getStorage() rồi shouldBlock(URL, options)
            Rules-->>Security: Khớp chặn hoặc cho qua
        end
        alt Quyết định BLOCK
            Security->>Security: m_blockedRequestCount tăng 1
            Security-->>Handler: BLOCK
            Handler-->>CEF: RV_CANCEL
        else Quyết định ALLOW
            Security->>Security: m_allowedRequestCount tăng 1
            Security-->>Handler: ALLOW
            Handler-->>CEF: RV_CONTINUE
        end
    else Request null
        Handler-->>CEF: RV_CONTINUE, giữ nguyên hai bộ đếm
    end
```

Khi bật, handler ánh xạ loại tài nguyên và dùng `Sec-Fetch-Site` để xác định first-party hoặc third-party. Nếu thiếu thông tin từ header, origin trùng với initiator được tính là first-party. Trường hợp còn lại giữ ngữ cảnh chưa xác định. Matcher lấy hostname từ URL HTTP(S), bỏ fragment, rồi xét **ngoại lệ domain → ngoại lệ URL → domain chặn → URL chặn**. Nếu chuyển đổi hoặc đánh giá request ném exception, handler ghi một lượt cho qua và trả `RV_CONTINUE`. Nếu tạo handler thất bại, adapter trả `nullptr` và luồng thống kê này không nhận request đó. [Ánh xạ request và xử lý lỗi](../secure-browser-sdk/src/cef_adapter/resource_request_handler.cpp#L11) · [Quyết định và thống kê](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L71) · [Thứ tự xét rule](../secure-browser-sdk/src/security_manager/adblock/rule_matcher.cpp#L67)

## 4. Thanh trạng thái hiển thị Blocked và Allowed

Qt gọi `refreshAdBlockStats()` lúc tạo cửa sổ, sau mỗi lần đổi công tắc và theo timer có khoảng lặp **250 ms**. `sb_sdk_adblock_get_request_stats()` đọc `blocked_requests`, `allowed_requests` và `enabled` từ các biến atomic của SDK. Khi trả `SB_OK`, Qt dùng `QSignalBlocker` trong lúc đồng bộ công tắc để tránh phát lại `toggled`, rồi cập nhật `QLabel` trên status bar. Hai số đếm phản ánh quyết định lọc tại callback. Chúng có thể được đọc ở hai thời điểm sát nhau khi có request đồng thời. [Timer và QLabel](../secure-browser-client-qt/ui/mainwindow.cpp#L57) · [Cập nhật status bar](../secure-browser-client-qt/ui/mainwindow.cpp#L153) · [C API đọc thống kê](../secure-browser-sdk/src/api/browser_adblock_api.cpp#L46)

```mermaid
sequenceDiagram
    participant IO as Callback tài nguyên trên CEF I/O
    participant SDK as SecurityManagerAdapter
    participant UI as Qt MainWindow
    participant Bar as QStatusBar và QLabel

    Note over SDK,Bar: Ví dụ đang có Blocked 12 và Allowed 40
    UI->>SDK: setAdBlockEnabled(false) qua C API
    UI->>SDK: Đọc thống kê ngay sau khi đổi cờ
    SDK-->>UI: Blocked 12, Allowed 40, enabled 0
    UI->>Bar: Hiện Blocked 12 và Allowed 40
    loop Ba lượt callback mang request ở trạng thái OFF
        IO->>SDK: recordAllowedRequest()
        IO-->>IO: Trả RV_CONTINUE cho CEF
    end
    UI->>SDK: QTimer gọi refreshAdBlockStats() ở lượt tiếp theo
    SDK-->>UI: Blocked 12, Allowed 43, enabled 0
    UI->>Bar: Hiện Blocked 12 và Allowed 43
```

Lúc tắt, SDK giữ tổng `Blocked` cũ **ngay tại thao tác ghi cờ**. Việc bấm công tắc không tăng `Allowed`. Số `Allowed` tăng khi callback thực sự nhận request và đi qua nhánh OFF, kể cả khi URL từng bị chặn lúc ON. Nếu một request đã vượt qua lần kiểm tra cờ trong `checkResourceRequest()` trước lúc người dùng tắt, quyết định chặn của request đang chạy đó vẫn có thể được ghi nhận sau khi đổi trạng thái. Khi các lượt xử lý đã bắt đầu lúc ON hoàn tất, `Blocked` đứng yên trong thời gian OFF. Cả hai số trở về 0 khi tạo SDK instance mới. [Nhánh OFF trong CEF](../secure-browser-sdk/src/cef_adapter/resource_request_handler.cpp#L52) · [Cờ bật/tắt và hai bộ đếm](../secure-browser-sdk/src/security_manager/security_manager_adapter.h#L41)

## 5. SDK triển khai bao nhiêu handler CEF?

**SDK browser triển khai 6 interface handler CEF.** Trong chế độ nhúng X11 của Qt client, có 5 interface tham gia. `CefRenderHandler` là interface thứ sáu và chỉ được cung cấp khi host có callback frame cho OSR. Đếm theo **interface**, nên bốn vai trò của `CefAdapter` được tính riêng dù chúng cùng nằm trên một object. [Runtime handler](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L13) · [Các vai trò của CefAdapter](../secure-browser-sdk/src/cef_adapter/cef_adapter.h#L13) · [ResourceRequestHandler](../secure-browser-sdk/src/cef_adapter/resource_request_handler.h#L11)

| Interface CEF | Lớp trong SDK | Callback dùng trong source |
| --- | --- | --- |
| `CefBrowserProcessHandler` | `RuntimeApp` | `OnContextInitialized()` đánh dấu runtime sẵn sàng. |
| `CefLifeSpanHandler` | `CefAdapter` | `OnAfterCreated()` lưu browser, `OnBeforeClose()` cập nhật trạng thái đóng, `OnBeforePopup()` hủy việc tạo cửa sổ popup. |
| `CefDisplayHandler` | `CefAdapter` | `OnAddressChange()` chuyển URL frame chính tới callback mà Qt đăng ký. |
| `CefRequestHandler` | `CefAdapter` | `GetResourceRequestHandler()` tạo handler cho request. |
| `CefResourceRequestHandler` | `ResourceRequestHandler` | `OnBeforeResourceLoad()` trả quyết định chặn hoặc cho qua. |
| `CefRenderHandler` | `CefAdapter` | `GetViewRect()`, `GetScreenInfo()`, `OnPopupSize()`, `OnPopupShow()` và `OnPaint()` phục vụ OSR. |

```mermaid
flowchart LR
    RuntimeApp --> Process["CefBrowserProcessHandler"]
    Adapter["CefAdapter / CefClient"] --> Life["CefLifeSpanHandler"]
    Adapter --> Display["CefDisplayHandler"]
    Adapter --> Request["CefRequestHandler"]
    Adapter --> Render["CefRenderHandler · OSR"]
    Request --> Resource["ResourceRequestHandler / CefResourceRequestHandler"]
```

`CefApp` và `CefClient` là vai trò cung cấp các interface trên. Chế độ cửa sổ Chromium riêng còn dùng `CefBrowserViewDelegate` và `CefWindowDelegate`. Hai delegate thuộc phần quản lý giao diện CEF Views. Bộ đếm AdBlock ghi quyết định từ resource callback, còn việc từ chối popup thuộc callback vòng đời browser. [RuntimeApp](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L13) · [Delegate cửa sổ riêng](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L10) · [OnBeforePopup](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L62)

## 6. Nạp file, parse rule và công bố snapshot

CMake chép `secure-browser-client-qt/rules/easylist.rules` thành `bin/adblock.rules`. Lúc chạy, Qt chọn file đó hoặc đường dẫn từ `--adblock-rules`, rồi truyền đường dẫn UTF-8 vào `sb_sdk_adblock_load_rules()`. Đường dẫn null hoặc rỗng trả `SB_ERROR_ARGUMENT`. `SecurityManagerAdapter` chuyển file cho `AdBlockLoader` đọc bằng `std::ifstream` ở chế độ binary. [Chép rule khi configure](../secure-browser-client-qt/CMakeLists.txt#L19) · [Chọn file ở Qt](../secure-browser-client-qt/ui/main.cpp#L56) · [Điểm vào nạp rule](../secure-browser-sdk/src/api/browser_adblock_api.cpp#L8)

```mermaid
sequenceDiagram
    participant Qt as Qt main()
    participant API as C API
    participant Security as SecurityManagerAdapter
    participant Loader as AdBlockLoader
    participant Parser as BasicRuleParser
    participant Current as Snapshot đang dùng

    Qt->>API: sb_sdk_adblock_load_rules(sdk, path)
    API->>Security: loadAdBlockRules(rulePath)
    Security->>Loader: loadFromFile(rulePath)
    Loader->>Loader: Mở file và tạo RuleStorage mới nếu mở được
    loop Từng dòng đến EOF, byte NUL hoặc lỗi đọc
        Loader->>Loader: Bỏ UTF-8 BOM đầu file và kiểm tra byte NUL
        opt Dòng không chứa NUL
            Loader->>Parser: parseLine(line)
            Parser-->>Loader: ParsedRule hoặc nullopt
            alt Có ParsedRule
                Loader->>Loader: dispatchRule() rồi tăng acceptedLines
            else Dòng được bỏ qua
                Loader->>Loader: Tăng ignoredLines
            end
        end
    end
    alt Đọc thành công đến hết file
        Loader->>Current: atomic_store snapshot mới sau khi parse xong
        API-->>Qt: SB_OK
    else Lỗi mở hoặc đọc file
        API-->>Qt: SB_ERROR_IO, giữ snapshot cũ
    else Gặp byte NUL
        API-->>Qt: SB_ERROR_ARGUMENT, giữ snapshot cũ
    end
```

### Một dòng rule đi vào đâu?

```mermaid
flowchart TD
    Line["parseLine() cắt khoảng trắng"] --> Skip{"Dòng trống, metadata hoặc dạng bỏ qua?"}
    Skip -->|Có| Ignored["Trả nullopt rồi tăng ignoredLines"]
    Skip -->|Không| Form{"Dạng rule?"}
    Form -->|"domain##.ads hoặc ##.ads"| CSS["parseCssRule()"]
    Form -->|"block-domain hoặc allow-domain"| Domain["parseDomainRule()"]
    Form -->|Network rule| Network["Tách @@ nếu có, rồi parseNetworkRule()"]
    Network --> Options["Tách option sau dấu $ nếu có và kiểm tra pattern"]
    Options -->|"Host anchor không có option"| Domain
    Options -->|"Host anchor có option hoặc mẫu chuỗi"| URL["Tạo URL_PATTERN"]
    CSS --> Valid{"Parse hợp lệ?"}
    Domain --> Valid
    URL --> Valid
    Options -->|"Option hoặc pattern không hỗ trợ"| Ignored
    Valid -->|Không| Ignored
    Valid -->|Có| Dispatch["dispatchRule() đưa rule vào RuleStorage mới"]
```

| Ví dụ | Nơi lưu |
| --- | --- |
| `block-domain ads.example` hoặc `\|\|ads.example^` | `blockedDomains` |
| `allow-domain trusted.example` hoặc `@@\|\|trusted.example^` | `exceptionDomains` |
| `/banner$image` hoặc `\|\|cdn.example^$image` | `urlBlockRules` với bit tài nguyên |
| `@@/banner/keep$image` | `urlExceptionRules` |
| `example.com##.ads` hoặc `##.ads` | `cssHidingRules` hoặc `globalCssRules`. Browser hiện lưu selector cho bước tích hợp giao diện sau này. |

Dòng comment, wildcard, regex và option ngoài tập hỗ trợ được bỏ qua ở cấp dòng. File có byte NUL hoặc lỗi I/O giữ snapshot cũ. File rỗng hợp lệ công bố bộ rule rỗng. Mỗi request cần so khớp giữ một `shared_ptr<const RuleStorage>` lấy từ `getStorage()`, nên request đang đánh giá có thể hoàn thành với bộ rule mà nó đã lấy. Qt gọi nạp rule lúc khởi động. Khi sửa file nguồn mặc định, build lại client để CMake chép file rồi mở lại ứng dụng. [Parser](../secure-browser-sdk/src/security_manager/adblock/rule_parser.cpp#L142) · [Nạp file và thay snapshot](../secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp#L42) · [Giữ snapshot khi xét request](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L76)
