# Luồng code hiện tại của Qt client và Secure Browser SDK

> Tài liệu lưu lại thiết kế và kiểm thử của SDK 1.x. SDK 2.0 đã gỡ AdBlock. Dùng [hướng dẫn build hiện tại](build-commands.md) và [bối cảnh dự án](../PROJECT_CONTEXT.md) khi làm việc với source hiện tại. [Mã nguồn SDK 1.x](https://github.com/vobinhan/secure-browser-adblock-demo/tree/54abf3320c8d6c0e0a1c55f82868f7b98f462d00).

Tài liệu theo dõi ứng dụng `secure-browser-client-qt` từ lúc chạy `main()` đến lúc giải phóng SDK. Qt dùng gói SDK đã build trong `stage/`. SDK chứa CEF, quản lý browser và thực thi AdBlock. [CMake của client](../secure-browser-client-qt/CMakeLists.txt) · [SDK instance](../secure-browser-sdk/src/sdk_core/sdk_instance.h)

## 1. `main.cpp` làm gì khi mở ứng dụng?

### Sơ đồ luồng xử lý trong `main()`

```mermaid
flowchart TD
    Start(["main(argc, argv)"]) --> Display{"DISPLAY có giá trị?"}
    Display -->|Không| ExitDisplay(["return 1 · Thiếu X11 hoặc XWayland"])
    Display -->|Có| Qt["Nếu QT_QPA_PLATFORM chưa đặt, chọn xcb<br/>Tạo QApplication"]
    Qt --> Platform{"Qt đang dùng xcb?"}
    Platform -->|Không| ExitPlatform(["return 1 · Sai Qt platform"])
    Platform -->|Có| Args["Đọc tham số dòng lệnh<br/>Dùng about:blank nếu thiếu --url"]
    Args --> Url{"initialUrl hợp lệ?"}
    Url -->|Không| ExitUrl(["return 2 · URL không hợp lệ"])
    Url -->|Có| CreateSdk["sb_sdk_create(nullptr, &handle)"]
    CreateSdk --> SdkReady{"Trả SB_OK?"}
    SdkReady -->|Không| ExitSdk(["return 1 · Tạo SDK thất bại"])
    SdkReady -->|Có| OwnSdk["unique_ptr sdk nhận quyền sở hữu handle"]

    OwnSdk --> LoadRules["sb_adblock_load_rules()<br/>Dùng easylist.rules hoặc file truyền qua --rules"]
    LoadRules --> RulesReady{"Trả SB_OK?"}
    RulesReady -->|Không| RuleError["return 2 · Ghi lỗi nạp rule"]
    RulesReady -->|Có| Profile{"Tạo QTemporaryDir thành công?"}
    Profile -->|Không| ProfileError["return 1 · Tạo profile thất bại"]
    Profile -->|Có| Init["Điền sb_runtime_config_t<br/>Gọi sb_runtime_initialize_x11()"]
    Init --> RuntimeReady{"Trả SB_OK?"}
    RuntimeReady -->|Không| RuntimeError["return 1 · Khởi tạo CEF thất bại"]
    RuntimeReady -->|Có| Window["Tạo MainWindow với sdk.get()<br/>Gọi window.show()"]
    Window --> EventLoop["app.exec()<br/>Qt xử lý sự kiện, timer poll CEF và tạo browser"]
    EventLoop --> Close["Đóng bình thường qua MainWindow<br/>Release browser rồi shutdown CEF"]
    Close --> LeaveMain["app.exec() trả mã thoát<br/>MainWindow và profile ra khỏi phạm vi"]

    RuleError --> Destroy
    ProfileError --> Destroy
    RuntimeError --> Destroy
    LeaveMain --> Destroy
    Destroy(["unique_ptr gọi sb_sdk_destroy() khi rời main()"])
```

Trong `main()`, `sb_runtime_initialize_x11()` khởi tạo runtime. Browser thực tế được tạo sau khi `app.exec()` bắt đầu chạy, qua `MainWindow::pollRuntime()` và `createBrowser()`. Mục 4 mô tả chi tiết phần CEF. [Hàm main](../secure-browser-client-qt/ui/main.cpp#L12) · [Hàm pollRuntime](../secure-browser-client-qt/ui/mainwindow.cpp#L104)

### Sequence diagram của `main()`

```mermaid
sequenceDiagram
    participant Main as main()
    participant Qt as QApplication
    participant Owner as unique_ptr sdk
    participant SDK as Public C API
    participant Window as MainWindow

    Main->>Main: Kiểm tra DISPLAY và chọn nền tảng Qt
    Main->>Qt: Tạo QApplication(argc, argv)
    Main->>Qt: Kiểm tra platformName() là xcb
    Main->>Main: Dùng QCommandLineParser để đọc tùy chọn URL và rule
    Main->>SDK: sb_sdk_create(nullptr, &handle)
    SDK-->>Main: SB_OK và ghi địa chỉ SDK vào handle
    Main->>Owner: Nhận handle và deleter sb_sdk_destroy
    Main->>SDK: sb_adblock_load_rules(sdk, path, &errorLine)
    SDK-->>Main: Kết quả nạp bộ mặc định
    break Nạp rule thất bại
        Main->>Owner: Rời phạm vi của main()
        Owner->>SDK: sb_sdk_destroy(handle)
        Main->>Main: Trả mã lỗi 2
    end
    Main->>Main: Tạo QTemporaryDir và điền sb_runtime_config_t
    Main->>SDK: sb_runtime_initialize_x11(sdk.get(), argc, argv, &config)
    SDK-->>Main: SB_OK sau khi bắt đầu runtime CEF
    Main->>Window: Tạo MainWindow(sdk.get(), initialUrl)
    Main->>Window: show()
    Main->>Qt: app.exec()
    loop Timer runtime khi chờ CEF sẵn sàng
        Qt->>Window: pollRuntime()
        Window->>SDK: sb_runtime_poll(m_sdk, &isReady)
        SDK-->>Window: Trả trạng thái sẵn sàng
    end
    Window->>SDK: createBrowser() gọi sb_browser_create_child()
    SDK-->>Window: Ghi browser handle vào m_browser
    Note over Qt,Window: Qt tiếp tục poll CEF trong khi cửa sổ đang mở
    Qt->>Window: closeEvent()
    Window->>SDK: beginClose() gọi sb_browser_close()
    loop Timer runtime trong lúc chờ browser đóng
        Qt->>Window: pollRuntime() gọi finishClose()
        Window->>SDK: sb_runtime_poll() rồi sb_browser_is_closed()
    end
    Window->>SDK: sb_browser_release()
    Window->>Window: Gán m_browser = nullptr
    Window->>SDK: sb_runtime_shutdown()
    Window->>Qt: QApplication::exit(m_exitCode)
    Qt-->>Main: app.exec() trả mã thoát
    Main->>Main: Hủy MainWindow và thư mục profile tạm
    Main->>Owner: Hủy unique_ptr khi rời main()
    Owner->>SDK: sb_sdk_destroy(handle)
```

Hai tham số đầu ra dùng cho hai handle khác nhau. `&handle` nhận SDK trong `main()`, còn `&m_browser` nhận browser trong `MainWindow::createBrowser()`. Khi đóng bình thường, browser được release trong `finishClose()` trước khi SDK handle được hủy. [Tạo và sở hữu SDK](../secure-browser-client-qt/ui/main.cpp#L45) · [Tạo browser](../secure-browser-client-qt/ui/mainwindow.cpp#L128) · [Đóng và release browser](../secure-browser-client-qt/ui/mainwindow.cpp#L168)

| Thứ tự | Đoạn code | Hành vi |
| --- | --- | --- |
| 1 | `DISPLAY`, `QT_QPA_PLATFORM`, `QApplication` | Kiểm tra biến `DISPLAY` để chạy trên X11 hoặc XWayland. Nếu chưa đặt Qt platform, client chọn `xcb`. Sau khi tạo `QApplication`, client kiểm tra Qt thực sự đang dùng `xcb` để có thể lấy XID của widget. |
| 2 | `QCommandLineParser`, `MainWindow::parseAddress()` | Đọc `--url` và `--rules`. URL nhập vào phải hợp lệ là HTTP hoặc HTTPS. Khi bỏ qua `--url`, client dùng `about:blank`. |
| 3 | `sb_sdk_create(nullptr, &handle)` | SDK cấp phát một `sb_sdk` và ghi địa chỉ vào `handle`. Tham số config `nullptr` chọn mặc định **AdBlock bật**. |
| 4 | `std::unique_ptr` với `sb_sdk_destroy` | `sdk` nhận quyền sở hữu handle. `sdk.get()` trả con trỏ để truyền vào C API hoặc cho `MainWindow` mượn. |
| 5 | `sb_adblock_load_rules()` | Nạp `easylist.rules` cạnh executable hoặc file truyền qua `--rules`. Nếu nạp lỗi, client báo tên file và thoát với mã `2` trước bước khởi tạo CEF. |
| 6 | `QTemporaryDir`, `sb_runtime_config_t`, `sb_runtime_initialize_x11()` | Tạo thư mục profile tạm và truyền đường dẫn subprocess, thư mục CEF, thư mục `locales/` và profile cho SDK. CMake lấy hai đường dẫn runtime và subprocess từ package. |
| 7 | `MainWindow window(sdk.get(), initialUrl)`, `window.show()`, `app.exec()` | Tạo form và chạy event loop Qt. Timer của `MainWindow` tiếp tục xử lý message loop CEF và tạo browser khi runtime sẵn sàng. |

[Khởi động và đọc tham số](../secure-browser-client-qt/ui/main.cpp#L12) · [Tạo SDK](../secure-browser-client-qt/ui/main.cpp#L45) · [Nạp mặc định](../secure-browser-client-qt/ui/main.cpp#L52) · [Cấu hình runtime và event loop](../secure-browser-client-qt/ui/main.cpp#L62)

```cpp
sb_sdk_t *handle = nullptr;
if (const auto status = sb_sdk_create(nullptr, &handle); status != SB_OK) {
    qCritical("Could not create SDK (%d).", status);
    return 1;
}
const std::unique_ptr<sb_sdk_t, decltype(&sb_sdk_destroy)> sdk(handle, sb_sdk_destroy);
```

`&handle` có kiểu `sb_sdk_t**`, cho phép `sb_sdk_create()` ghi vào biến con trỏ của caller. Bên trong C API, `std::make_unique<sb_sdk>()` xây dựng instance và `instance.release()` chuyển quyền sở hữu qua `*sdk`. `decltype(&sb_sdk_destroy)` là kiểu hàm giải phóng mà `unique_ptr` cần. Khi `sdk` ra khỏi phạm vi, deleter gọi `sb_sdk_destroy()`. [Cài đặt create và destroy](../secure-browser-sdk/src/api/sdk_api.cpp#L6) · [Khai báo opaque handle](../secure-browser-sdk/include/secure_browser/secure_browser.h#L20)

## 2. AdBlock bắt đầu, xử lý request và kết thúc ở đâu?

### Tạo engine và nạp rule

`sb_sdk_create()` xây dựng `sb_sdk`, rồi constructor của `sb_sdk` xây dựng `SecurityManager`. Constructor của manager xây dựng `AdBlockEngine` theo giá trị cấu hình. Engine bắt đầu với bộ rule rỗng và bộ đếm bằng `0`. AdBlock có trạng thái ngay khi SDK được tạo, trước khi CEF khởi động. [SDK instance](../secure-browser-sdk/src/sdk_core/sdk_instance.h#L11) · [SecurityManager](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/security/security_manager.h#L7) · [AdBlockEngine](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.h#L9)

Hai C API nạp rule chuyển sang `AdBlockEngine::loadRules(path, lineError)`. Parser đọc và kiểm tra file rồi `RuleStore::publishSnapshot()` thay bộ đang hoạt động. Mỗi request giữ một `shared_ptr<const RuleSet>` để đánh giá trên snapshot tại thời điểm bắt đầu. Khi file lỗi, SDK giữ snapshot cũ và báo mã lỗi cùng số dòng nếu có. [C API nạp rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp) · [Parser](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp#L69) · [RuleStore](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rules.h)

Qt client dùng tập domain đã nhập từ EasyList. Khi mở một trang tin, SDK xét riêng URL trang chính và URL của từng tài nguyên. `block-domain` áp dụng cho hostname khớp và các subdomain của nó. File `adblock.rules` còn là file mẫu để thử rule custom. [Cách nạp EasyList](../secure-browser-client-qt/README.md) · [Rule mẫu](../secure-browser-client-qt/rules/adblock.rules) · [Hàm so khớp domain](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp#L9)

### Từ callback CEF đến quyết định chặn

```mermaid
sequenceDiagram
    participant CEF as CEF / Chromium
    participant Adapter as CefAdapter
    participant Handler as AdBlockRequestHandler
    participant Manager as SecurityManager
    participant Engine as AdBlockEngine
    participant Rules as RuleStore và matcher

    CEF->>Adapter: GetResourceRequestHandler()
    Adapter-->>CEF: Handler mới cho request
    CEF->>Handler: OnBeforeResourceLoad(request)
    Handler->>Manager: getAdBlock()
    Manager-->>Handler: Tham chiếu engine của SDK instance
    Handler->>Engine: checkRequest(request.GetURL())
    alt AdBlock bật
        Engine->>Rules: getSnapshot() rồi matchRequest()
        Rules-->>Engine: ALLOW hoặc BLOCK
    else AdBlock tắt
        Engine->>Engine: Giữ quyết định mặc định ALLOW
    end
    Engine->>Engine: Tăng allowed hoặc blocked
    Engine-->>Handler: Quyết định
    alt Chặn tài liệu chính
        Handler-->>CEF: RV_CONTINUE sau khi chuẩn bị HTML nội bộ
        CEF->>Handler: GetResourceHandler()
        Handler-->>CEF: Trang HTML 403 trong bộ nhớ
    else Chặn tài nguyên phụ
        Handler-->>CEF: RV_CANCEL
    else Cho phép
        Handler-->>CEF: RV_CONTINUE
    end
```

Trong `OnBeforeResourceLoad()`, handler chuyển URL đích trực tiếp cho engine qua `SecurityManager`. Public C API `sb_adblock_check_request()` là entry point để ứng dụng khác gọi cùng engine, chẳng hạn khi kiểm thử một URL bằng C. Luồng request của browser chạy bên trong SDK sau khi client đã yêu cầu tạo browser. [CEF callback và quyết định](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L19) · [Getter tạo handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L116) · [C API kiểm tra URL](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L18)

Khi bật, `matchRequest()` phân tích URL một lần rồi xét bộ đang hoạt động theo thứ tự **cho phép URL chính xác → cho phép domain → chặn domain → chặn tiền tố URL**. Với URL không khớp rule, URL không hợp lệ hoặc AdBlock đang tắt, engine trả `ALLOW`. Bộ đếm ghi số lần engine đánh giá, gồm cả các lần gọi trực tiếp qua C API. Nếu tạo handler hoặc đánh giá request lỗi trước khi xác định `BLOCK`, CEF đi theo luồng tải bình thường. Nếu đã xác định `BLOCK` nhưng tạo trang thông báo thất bại, handler hủy request. [Matcher](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp) · [Engine và bộ đếm](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L13) · [Xử lý lỗi trong adapter](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L23)

### Sequence diagram khi bật AdBlock (ON)

```mermaid
sequenceDiagram
    actor User as Người dùng
    participant UI as MainWindow
    participant API as Public C API
    participant CEF as CEF
    participant Handler as AdBlockRequestHandler
    participant Engine as AdBlockEngine

    User->>UI: Bấm bật AdBlock
    UI->>API: sb_adblock_set_enabled(m_sdk, 1)
    API->>Engine: setEnabled(true) qua SecurityManager
    Engine->>Engine: m_isEnabled.store(true)
    API-->>UI: SB_OK
    UI->>UI: Đổi nhãn thành AdBlock on
    UI->>API: sb_browser_reload(m_sdk, m_browser)
    API->>CEF: ReloadIgnoreCache()

    par CEF xử lý request sau khi reload
        loop Mỗi request đi qua handler
            Note over CEF,Handler: CefAdapter tạo handler qua GetResourceRequestHandler()
            CEF->>Handler: OnBeforeResourceLoad(request)
            Handler->>Engine: checkRequest(url) qua SecurityManager
            Engine->>Engine: getSnapshot() rồi matchRequest()
            alt Quyết định ALLOW
                Engine->>Engine: Tăng allowed
                Engine-->>Handler: SB_DECISION_ALLOW
                Handler-->>CEF: RV_CONTINUE
            else Quyết định BLOCK
                Engine->>Engine: Tăng blocked
                Engine-->>Handler: SB_DECISION_BLOCK
                alt Request tài liệu chính
                    Handler-->>CEF: RV_CONTINUE sau khi tạo trang chặn
                    CEF->>Handler: GetResourceHandler()
                    Handler-->>CEF: HTML 403 nội bộ
                else Request tài nguyên phụ
                    Handler-->>CEF: RV_CANCEL
                end
            end
        end
    and Qt đọc thống kê theo timer
        loop Mỗi 200 ms
            UI->>API: updateStats() gọi sb_adblock_get_stats()
            API->>Engine: getStats() qua SecurityManager
            Engine-->>API: blocked và allowed
            API-->>UI: SB_OK và stats
            UI->>UI: Cập nhật nhãn Blocked / Allowed
        end
    end
```

Các request sau khi reload được đánh giá bằng bộ rule đang nạp. Khi chặn tài liệu chính, CEF hiển thị trang **Page blocked by AdBlock** từ HTML nội bộ. [Nút AdBlock](../secure-browser-client-qt/ui/mainwindow.cpp#L50) · [Engine](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L13) · [Phản hồi của handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L23)

### Sequence diagram khi tắt AdBlock (OFF)

```mermaid
sequenceDiagram
    actor User as Người dùng
    participant UI as MainWindow
    participant API as Public C API
    participant CEF as CEF
    participant Handler as AdBlockRequestHandler
    participant Engine as AdBlockEngine

    User->>UI: Bấm tắt AdBlock
    UI->>API: sb_adblock_set_enabled(m_sdk, 0)
    API->>Engine: setEnabled(false) qua SecurityManager
    Engine->>Engine: m_isEnabled.store(false)
    API-->>UI: SB_OK
    UI->>UI: Đổi nhãn thành AdBlock off
    UI->>API: sb_browser_reload(m_sdk, m_browser)
    API->>CEF: ReloadIgnoreCache()

    par CEF xử lý request sau khi reload
        loop Mỗi request đi qua handler
            Note over CEF,Handler: CefAdapter vẫn tạo handler cho request
            CEF->>Handler: OnBeforeResourceLoad(request)
            Handler->>Engine: checkRequest(url) qua SecurityManager
            Engine->>Engine: Bỏ qua matcher và tăng allowed
            Engine-->>Handler: SB_DECISION_ALLOW
            Handler-->>CEF: RV_CONTINUE
            CEF->>CEF: Tiếp tục tải tài nguyên
        end
    and Qt đọc thống kê theo timer
        loop Mỗi 200 ms
            UI->>API: updateStats() gọi sb_adblock_get_stats()
            API->>Engine: getStats() qua SecurityManager
            Engine-->>API: blocked và allowed
            API-->>UI: SB_OK và stats
            UI->>UI: Cập nhật nhãn Blocked / Allowed
        end
    end
```

OFF chỉ đổi cờ của engine. Bộ đếm vẫn cộng dồn theo vòng đời SDK, nên `Blocked` có thể tiếp tục hiển thị số đã tích lũy lúc ON, còn mỗi lần đánh giá request khi OFF tăng `Allowed`. [Đổi cờ và đọc thống kê](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L34) · [Đánh giá của engine](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L13) · [Cập nhật status bar](../secure-browser-client-qt/ui/mainwindow.cpp#L145)

### Khi nào các handle và trạng thái được giải phóng?

| Đối tượng | Tạo và sở hữu | Giải phóng |
| --- | --- | --- |
| `sb_sdk_t*` | `sb_sdk_create()` cấp phát. `unique_ptr` trong `main.cpp` sở hữu. `MainWindow::m_sdk` chỉ mượn để gọi API. | Sau khi CEF đã shutdown và `main()` kết thúc, deleter gọi `sb_sdk_destroy()` rồi SDK thực hiện `delete sdk`. API nhận con trỏ theo giá trị nên biến raw `handle` trong caller không được tự gán `nullptr`. |
| `sb_browser_t*` | `BrowserManager::createBrowser()` xây dựng `sb_browser` chứa `CefAdapter`. `BrowserManager` giữ `unique_ptr` và trả con trỏ mượn cho `MainWindow::m_browser`. | `OnBeforeClose()` xóa tham chiếu `CefBrowser` trong adapter và đánh dấu browser đã đóng. `sb_browser_release()` gọi `BrowserManager::release()` để reset con trỏ sở hữu. Sau khi release thành công, `MainWindow::finishClose()` gán `m_browser = nullptr`. |
| `AdBlockRequestHandler` | `GetResourceRequestHandler()` tạo một object cho request. CEF quản lý qua `CefRefPtr`. | Object và tham chiếu trang chặn của nó được giải phóng khi tham chiếu cuối cùng hết hiệu lực. Đầu mỗi lần `OnBeforeResourceLoad()`, handler đặt `m_blockedPage = nullptr` để dùng kết quả của lần đánh giá mới. |
| `AdBlockEngine`, rule và bộ đếm | `SecurityManager` sở hữu engine theo giá trị. Engine giữ `RuleStore`, cờ bật/tắt và bộ đếm atomic. | Hủy SDK sẽ hủy manager và engine. Snapshot rule được giải phóng khi hết chủ sở hữu. Bấm Off chỉ đổi cờ, rule và bộ đếm tiếp tục tồn tại đến khi hủy SDK. |

[Hủy SDK và điều kiện runtime](../secure-browser-sdk/src/api/sdk_api.cpp#L21) · [Quyền sở hữu browser](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L67) · [Release trong SDK](../secure-browser-sdk/src/api/browser_api.cpp#L283) · [Clear browser handle trong Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L168)

## 3. `SecurityManager` quản lý tính năng bằng thiết kế nào?

```text
sb_sdk
├── m_security   SecurityManager
│   └── m_adBlock   AdBlockEngine
├── m_runtime    CefRuntime      (khi build có CEF)
└── m_browsers   BrowserManager  (khi build có CEF)
```

- **Composition** là cách quản lý tính năng hiện tại. `sb_sdk` chứa `SecurityManager` và manager chứa đúng một `AdBlockEngine` theo giá trị. Mỗi SDK instance có engine, rule và bộ đếm riêng. Manager nhận cấu hình ban đầu rồi trả tham chiếu engine qua `getAdBlock()`. Tại đây trách nhiệm chính là gom quyền sở hữu và cho các điểm gọi nội bộ truy cập engine.
- **Adapter** nằm ở ranh giới CEF. `CefAdapter` cung cấp `AdBlockRequestHandler` để đọc URL từ callback và chuyển kết quả engine thành hành động của CEF.
- **Facade ở public C API**. Ứng dụng gọi các hàm `sb_*` qua opaque handle. C API chuyển tiếp sang manager, engine hoặc browser tương ứng. `SecurityManager` hiện là object nội bộ và chỉ có getter AdBlock. Callback `OnBeforePopup()` trả `true` để giữ mô hình một browser view, chưa có engine Popup Blocker trong manager.
- **Immutable snapshot** là kỹ thuật quản lý rule đang được dùng. `RuleStore` trao đổi con trỏ snapshot bằng `atomic_load` và `atomic_store`. Matcher là hàm `matchRequest()`. Mã hiện tại có một implementation so khớp cố định.

[SecurityManager](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/security/security_manager.h) · [SDK instance](../secure-browser-sdk/src/sdk_core/sdk_instance.h) · [CefAdapter](../secure-browser-sdk/src/cef_adapter/cef_adapter.h#L9) · [Callback popup](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L74) · [RuleStore](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rules.h)

## 4. CEF bắt đầu và kết thúc một vòng đời như thế nào?

1. **Khởi tạo runtime.** `main()` gọi `sb_runtime_initialize_x11()`, rồi C API gọi `CefRuntime::initialize(..., RuntimeMode::X11Child)`. SDK kiểm tra đường dẫn tuyệt đối, quyền chạy subprocess và thư mục runtime. SDK điền `CefSettings` và gọi `CefInitialize()` trên main thread. `RuntimeApp::OnBeforeCommandLineProcessing()` cấu hình `ozone-platform=x11`. Khi Chromium chạy executable `secure_browser_subprocess`, `main()` của executable đó gọi `CefExecuteProcess()`.
2. **Chờ CEF sẵn sàng.** `MainWindow` chạy `m_runtimeTimer` mỗi 10 ms. `pollRuntime()` gọi `sb_runtime_poll()`, qua đó SDK gọi `CefDoMessageLoopWork()`. CEF báo sẵn sàng bằng `RuntimeApp::OnContextInitialized()`. `pollRuntime()` dùng cờ này để gọi `createBrowser()`. Client bắt đầu quy trình đóng nếu chưa sẵn sàng sau 15 giây.
3. **Tạo Chromium trong vùng Qt.** `createBrowser()` lấy `browserView->winId()` cùng kích thước pixel và gọi `sb_browser_create_child()`. C API kiểm tra đúng thread và chế độ X11 rồi chuyển sang `BrowserManager::createChild()`. Manager gọi `CefWindowInfo::SetAsChild()` và `CefBrowserHost::CreateBrowserSync()`. `CefAdapter::OnAfterCreated()` giữ tham chiếu tới `CefBrowser`. Chromium vẽ trực tiếp vào cửa sổ con native. `MainWindow::eventFilter()` đưa resize và focus của vùng chứa qua `sb_browser_resize_child()` và `sb_browser_set_focus()`.
4. **Yêu cầu đóng.** `MainWindow::closeEvent()` hoãn việc đóng cửa sổ và gọi `beginClose()`. Hàm này dừng timer thống kê, vô hiệu hóa thanh điều hướng và yêu cầu `sb_browser_close()`. `CefAdapter::close()` gọi `CloseBrowser(true)`. Timer runtime vẫn chạy để CEF xử lý callback đóng.
5. **Kết thúc runtime.** `OnBeforeClose()` đánh dấu đã đóng. `finishClose()` chờ `sb_browser_is_closed()`, gọi `sb_browser_release()` và clear `m_browser`. `sb_runtime_shutdown()` kiểm tra browser handle đã được release rồi gọi `CefShutdown()` và clear `m_app`. Qt dừng timer runtime, chấp nhận đóng cửa sổ và thoát event loop. `main()` ra khỏi phạm vi và `unique_ptr` hủy SDK.

`sb_sdk_create()` và `CefInitialize()` là hai mốc riêng. SDK policy có thể chạy độc lập, còn bản browser khởi tạo CEF tối đa một lần trong tiến trình hiện tại. Cờ `g_hasStartedCef` được đặt trước lần gọi `CefInitialize()` và vẫn được giữ sau shutdown. Các thao tác browser/runtime chạy trên thread đã khởi tạo CEF. [Luồng runtime](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L42) · [Subprocess](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/examples/cef_subprocess.cpp) · [Tạo browser con](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L56) · [Shutdown phía Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L152)

```mermaid
sequenceDiagram
    participant Qt as main() và MainWindow
    participant API as Public C API
    participant SDK as CefRuntime và BrowserManager
    participant CEF

    Qt->>API: sb_sdk_create(nullptr, &handle)
    Qt->>API: sb_adblock_load_rules()
    Qt->>API: sb_runtime_initialize_x11()
    API->>SDK: initialize(X11Child)
    SDK->>CEF: CefInitialize()
    loop Qt poll trong lúc chờ runtime sẵn sàng
        Qt->>API: sb_runtime_poll()
        API->>SDK: poll()
        SDK->>CEF: CefDoMessageLoopWork()
    end
    CEF-->>SDK: OnContextInitialized()
    Qt->>API: sb_browser_create_child(winId, size, &m_browser)
    API->>SDK: createChild()
    SDK->>CEF: SetAsChild() và CreateBrowserSync()
    CEF-->>SDK: OnAfterCreated()
    Qt->>API: sb_browser_close()
    API->>CEF: Qua adapter, CloseBrowser(true)
    loop Qt tiếp tục poll khi browser đang đóng
        Qt->>API: sb_runtime_poll()
        API->>SDK: poll()
        SDK->>CEF: CefDoMessageLoopWork()
    end
    CEF-->>SDK: OnBeforeClose()
    Qt->>API: sb_browser_is_closed() rồi sb_browser_release()
    Qt->>API: sb_runtime_shutdown()
    API->>SDK: shutdown()
    SDK->>CEF: CefShutdown()
    Qt->>API: unique_ptr gọi sb_sdk_destroy()
```

Nếu `sb_runtime_poll()` trả lỗi, code hiện tại gọi `QApplication::exit(1)` ngay. Nhánh này không đi qua `finishClose()`. `sb_sdk_destroy()` bỏ qua việc xóa SDK nếu runtime vẫn khởi tạo, nên phần shutdown ở trên mô tả đường chạy bình thường. [Nhánh lỗi khi poll](../secure-browser-client-qt/ui/mainwindow.cpp#L104) · [Điều kiện của destroy](../secure-browser-sdk/src/api/sdk_api.cpp#L21)

## 5. CMake xuất C API và tạo thư viện ở đâu?

### C API nằm ở header và file triển khai

`include/secure_browser/` có `secure_browser.h` cho vòng đời SDK, `adblock.h` cho rule và thống kê, `browser.h` cho CEF runtime/browser. Các header dùng kiểu dữ liệu C và khai báo hàm trong `extern "C"` khi được include từ C++. Vì vậy symbol xuất ra mang tên C như `sb_sdk_create`. Phần cài đặt được biên dịch từ các file C++ dưới `src/api/`. `SB_API` dùng default visibility trên GCC/Clang khi build shared và dùng `dllexport`/`dllimport` cho shared trên Windows. [Public header](../secure-browser-sdk/include/secure_browser/secure_browser.h#L4) · [AdBlock API](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/include/secure_browser/adblock.h#L24) · [Browser API](../secure-browser-sdk/include/secure_browser/browser.h#L108)

### Các đoạn CMake chịu trách nhiệm build và install

```cmake
add_library(secure_browser_static STATIC ${SDK_SOURCES})
add_library(secure_browser_shared SHARED ${SDK_SOURCES})

target_compile_definitions(secure_browser_shared PRIVATE SB_SHARED SB_EXPORTS INTERFACE SB_SHARED)
```

| Cấu hình | Tác dụng |
| --- | --- |
| `set(SDK_SOURCES ...)` và `list(APPEND SDK_SOURCES ...)` | Luôn biên dịch `sdk_api.cpp`, `adblock_api.cpp` và module AdBlock. Khi `SB_BUILD_BROWSER=ON`, thêm `browser_api.cpp`, runtime, manager và adapter. |
| `add_library(... STATIC/SHARED ...)` | Build cả hai target từ cùng nguồn. Tên file trên Linux là `libsecure_browser_static.a` và `libsecure_browser.so`. Shared lib có version `1.1.0` và `SOVERSION 1`. |
| `target_include_directories(... PUBLIC ...)` | Đưa `include/` vào include path khi build source. Package đã cài chuyển đường dẫn sang thư mục include của prefix. |
| `CXX_VISIBILITY_PRESET hidden` và `target_compile_definitions(... SB_SHARED SB_EXPORTS ...)` | Mặc định ẩn các symbol triển khai C++. Shared target bật macro để `SB_API` đánh dấu các API cần export. |
| `SB_BUILD_BROWSER`, `SB_WITH_CEF`, `SB_BUNDLE_CEF` | `SB_BUILD_BROWSER` chọn có biên dịch browser hay không. Khi bật, CMake định nghĩa `SB_WITH_CEF` cho SDK và link CEF, wrapper, X11. `SB_BUNDLE_CEF=ON` cài thêm libcef, subprocess và tài nguyên vào package. Shared lib cài kèm trỏ tới runtime qua RPATH tương đối với `$ORIGIN`. |
| `install(TARGETS ... EXPORT ...)`, `install(DIRECTORY include/ ...)`, `install(EXPORT ...)` | Cài hai thư viện, header và file mô tả imported targets. `browser.h` được cài khi build có browser. Package đưa ra `SecureBrowser::static`, `SecureBrowser::shared` và `SecureBrowser::subprocess` với bản browser. |
| `configure_package_config_file()` và `write_basic_package_version_file()` | Tạo `SecureBrowserConfig.cmake` và file version cho `find_package(SecureBrowser 1.1 CONFIG REQUIRED)`. Package kèm CEF thiết lập `SecureBrowser_RUNTIME_DIR` và tìm `libcef.so` từ thư mục cài tương ứng. |

[Khai báo source và library targets](../secure-browser-sdk/CMakeLists.txt#L28) · [Liên kết và bundle CEF](../secure-browser-sdk/CMakeLists.txt#L72) · [Cài SDK và xuất CMake package](../secure-browser-sdk/CMakeLists.txt#L148) · [CMake package config](../secure-browser-sdk/cmake/SecureBrowserConfig.cmake.in)

### Qt client sử dụng các target đã cài

`secure-browser-client-qt/CMakeLists.txt` gọi `find_package(SecureBrowser 1.1 CONFIG REQUIRED)` và link `Qt6::Widgets SecureBrowser::shared`. Preset `desktop` trỏ `CMAKE_PREFIX_PATH` tới bản 1.1.0 đã cài. `target_compile_definitions()` truyền `SB_CLIENT_SUBPROCESS` và `SB_CLIENT_RUNTIME_DIR` từ package vào `main.cpp`. `AUTOUIC ON` tạo `ui_mainwindow.h` từ form. Target `easylist_rules` tạo file mặc định cạnh executable. [CMake client](../secure-browser-client-qt/CMakeLists.txt) · [Preset Qt Creator](../secure-browser-client-qt/CMakePresets.json)

## 6. Ai xử lý thanh điều hướng và thanh trạng thái?

`ui/mainwindow.ui` khai báo `navigationBar` là một `QFrame` chứa các nút và ô địa chỉ, bên dưới là `browserView` và `statusBar`. `MainWindow::MainWindow()` gọi `setupUi(this)` rồi đăng ký các lambda bằng `connect()`. Thanh điều hướng bị khóa từ form, được bật khi `createBrowser()` thành công và bị khóa lại ở `beginClose()`. [Bố cục form](../secure-browser-client-qt/ui/mainwindow.ui#L16) · [Kết nối tín hiệu](../secure-browser-client-qt/ui/mainwindow.cpp#L18)

| Điều khiển | Hàm hoặc tín hiệu | Hành vi khi thao tác |
| --- | --- | --- |
| Ô địa chỉ | `QLineEdit::returnPressed` → `parseAddress()` → `sb_browser_navigate()` | Bỏ khoảng trắng đầu/cuối, thêm `https://` nếu thiếu scheme, kiểm tra địa chỉ, rồi gọi `CefFrame::LoadURL()`. Khi API thành công, ô địa chỉ hiện URL đã chuẩn hóa mà người dùng vừa nhập. |
| Back | `backButton::clicked` → `sb_browser_go_back()` | CEF gọi `GoBack()` khi `CanGoBack()` đúng. |
| Forward | `forwardButton::clicked` → `sb_browser_go_forward()` | CEF gọi `GoForward()` khi `CanGoForward()` đúng. |
| Reload | `reloadButton::clicked` → `sb_browser_reload()` | CEF gọi `ReloadIgnoreCache()`. |
| AdBlock on/off | `adblockButton::toggled` → `sb_adblock_set_enabled()` | Đổi cờ của engine, đổi nhãn nút và reload trang. Khi đổi cờ lỗi, `QSignalBlocker` giúp khôi phục nút mà không kích hoạt lại callback. |

`addressEdit` giữ URL nhập gần nhất. Client chưa nối callback cập nhật ô địa chỉ khi bấm link, redirect, Back hay Forward. Hai nút Back và Forward dùng cùng trạng thái enable của cả thanh, còn SDK tự kiểm tra lịch sử trước khi điều hướng. [Xử lý URL và nút trong Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L34) · [Điều hướng ở tầng C API](../secure-browser-sdk/src/api/browser_api.cpp#L173)

Thanh trạng thái hiển thị **thông báo tạm thời** và một **nhãn bộ đếm cố định**.

| Khi nào | Hàm cập nhật | Hiển thị |
| --- | --- | --- |
| Khi tạo `MainWindow` | `statusBar->showMessage()`, `statusBar->addPermanentWidget()`, `updateStats()` | Hiện `Starting Chromium…` và đọc bộ đếm lần đầu. |
| Khi tạo được browser | `createBrowser()` | Gọi `clearMessage()` và bắt đầu `m_statsTimer` với chu kỳ 200 ms. |
| Mỗi nhịp timer thống kê | `updateStats()` → `sb_adblock_get_stats()` → `AdBlockEngine::getStats()` | Nếu API trả `SB_OK`, cập nhật `m_statsLabel` thành `Blocked: N   Allowed: M`. |
| URL không hợp lệ hoặc đổi AdBlock lỗi | Lambda của ô địa chỉ hoặc nút AdBlock | `showMessage(..., 4000)` hiển thị lỗi trong 4 giây. |
| Bắt đầu đóng cửa sổ | `beginClose()` | Dừng timer thống kê. Timer CEF tiếp tục chạy cho đến khi `finishClose()` shutdown runtime. |

CEF ghi bộ đếm khi đánh giá request. Qt đọc lại theo timer, nên status bar có thể trễ đến nhịp cập nhật tiếp theo và các số là tổng từ lúc tạo SDK. [Timer và status bar](../secure-browser-client-qt/ui/mainwindow.cpp#L30) · [Cập nhật và dừng thống kê](../secure-browser-client-qt/ui/mainwindow.cpp#L140) · [Đọc bộ đếm trong SDK](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L28)
