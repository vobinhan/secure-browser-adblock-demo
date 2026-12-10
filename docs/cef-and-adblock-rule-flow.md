# Khởi tạo CEF và nạp rule AdBlock

> Tài liệu lưu lại thiết kế và kiểm thử của SDK 1.x. SDK 2.0 đã gỡ AdBlock. Dùng [hướng dẫn build hiện tại](build-commands.md) và [bối cảnh dự án](../PROJECT_CONTEXT.md) khi làm việc với source hiện tại. [Mã nguồn SDK 1.x](https://github.com/vobinhan/secure-browser-adblock-demo/tree/54abf3320c8d6c0e0a1c55f82868f7b98f462d00).

Qt client trên Linux dùng SDK để khởi tạo CEF, rồi nhúng cửa sổ Chromium vào `browserView` qua X11 hoặc XWayland. Client nạp rule AdBlock trước khi khởi tạo CEF. Khi Chromium bắt đầu tải trang, callback trong SDK đánh giá từng URL bằng bộ rule đã nạp trong bộ nhớ. [Điểm vào của Qt client](../secure-browser-client-qt/ui/main.cpp#L45) · [Callback request trong SDK](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L19)

## 1. Khởi tạo CEF và nhúng Chromium vào Qt

### Thứ tự khởi tạo

1. **Chuẩn bị thư viện và subprocess.** SDK build với `SB_BUILD_BROWSER=ON` liên kết CEF và tạo `secure_browser_subprocess`. Khi đóng gói với `SB_BUNDLE_CEF=ON`, SDK cài CEF và tài nguyên runtime cùng package. Qt client tìm package bằng `find_package(SecureBrowser 1.1 CONFIG ...)`, link `SecureBrowser::shared` và lấy đường dẫn subprocess, runtime từ package. [CMake của SDK](../secure-browser-sdk/CMakeLists.txt#L75) · [CMake của Qt client](../secure-browser-client-qt/CMakeLists.txt#L8)
2. **Tạo ứng dụng Qt và handle SDK.** `main()` kiểm tra `DISPLAY`, chọn `xcb` nếu chưa có `QT_QPA_PLATFORM` và kiểm tra Qt thực sự chạy với `xcb`. Sau `sb_sdk_create(nullptr, &handle)`, client nạp rule và tạo thư mục profile tạm. `sb_runtime_config_t` mang bốn đường dẫn tuyệt đối cho subprocess, resources, locales và root cache. [Tạo ứng dụng và SDK](../secure-browser-client-qt/ui/main.cpp#L12) · [Cấu hình runtime](../secure-browser-client-qt/ui/main.cpp#L62)
3. **Khởi tạo browser process.** `sb_runtime_initialize_x11()` gọi `initializeRuntime()` với mode `X11Child`. `CefRuntime::initialize()` kiểm tra đường dẫn, quyền chạy subprocess và `DISPLAY`, sau đó điền `CefSettings` và gọi `CefInitialize(CefMainArgs(argc, argv), settings, app, nullptr)`. `settings.command_line_args_disabled` được bật và `RuntimeApp::OnBeforeCommandLineProcessing()` thêm `ozone-platform=x11` cho browser process. Cờ `g_hasStartedCef` giới hạn mỗi process ở một lần gọi `CefInitialize()` sau khi qua kiểm tra cấu hình. [C API runtime](../secure-browser-sdk/src/api/browser_api.cpp#L74) · [Cấu hình CEF](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L13)
4. **Chờ CEF sẵn sàng trong event loop Qt.** `CefInitialize()` thành công cho phép client mở `MainWindow`. `QTimer` gọi `pollRuntime()` mỗi 10 ms trên thread Qt đã khởi tạo CEF. `sb_runtime_poll()` chạy `CefDoMessageLoopWork()` và đọc cờ do `RuntimeApp::OnContextInitialized()` đặt. Client cho tối đa 15 giây để nhận trạng thái ready. [Message loop của SDK](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L80) · [Timer và kiểm tra ready](../secure-browser-client-qt/ui/mainwindow.cpp#L104)
5. **Tạo cửa sổ Chromium con.** Qt đặt `Qt::WA_NativeWindow` cho `browserView` và lấy X11 Window ID qua `winId()`. `getViewportPixels()` đổi kích thước widget sang pixel theo `devicePixelRatioF()`. `sb_browser_create_child()` chuyển ID sang `CefWindowHandle` rồi gọi `BrowserManager::createChild()`. Manager dùng `CefWindowInfo::SetAsChild(parent, CefRect(...))` và `CefBrowserHost::CreateBrowserSync()`. `CefAdapter::OnAfterCreated()` lưu `CefBrowser`. Chromium vẽ trực tiếp trong cửa sổ con. [Tạo browser ở Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L128) · [Tạo native child ở SDK](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L56)

```mermaid
sequenceDiagram
    participant Main as main() / MainWindow
    participant API as Public C API
    participant Runtime as CefRuntime / RuntimeApp
    participant CEF as CEF browser process
    participant Manager as BrowserManager
    participant Adapter as CefAdapter

    Main->>API: sb_sdk_create() và sb_adblock_load_rules()
    Main->>API: sb_runtime_initialize_x11(config)
    API->>Runtime: initialize(mode = X11Child)
    Runtime->>CEF: CefInitialize(mainArgs, settings, app, nullptr)
    CEF->>Runtime: OnBeforeCommandLineProcessing()
    Runtime-->>API: SB_OK khi khởi tạo thành công
    API-->>Main: SB_OK
    Main->>Main: show() rồi chạy event loop Qt
    loop QTimer gọi pollRuntime()
        Main->>API: sb_runtime_poll(&isReady)
        API->>Runtime: poll(isReady)
        Runtime->>CEF: CefDoMessageLoopWork()
        opt Khi context đã sẵn sàng
            CEF->>Runtime: OnContextInitialized()
        end
        Runtime-->>Main: Trạng thái isReady qua C API
    end
    Main->>Main: browserView.winId() và getViewportPixels()
    Main->>API: sb_browser_create_child(parentXid, kích thước)
    API->>Manager: createChild()
    Manager->>Manager: CefWindowInfo::SetAsChild()
    Manager->>CEF: CefBrowserHost::CreateBrowserSync(..., adapter, ...)
    CEF->>Adapter: OnAfterCreated(browser)
    Manager-->>Main: Handle sb_browser_t qua C API
```

**Tiến trình con.** CEF dùng đường dẫn `browser_subprocess_path` để chạy `secure_browser_subprocess` khi cần. `main()` của executable này gọi `CefExecuteProcess(CefMainArgs(argc, argv), nullptr, nullptr)` và trả mã thoát của CEF nếu mã đó không âm. Đây là entry point riêng với `main()` của Qt. [Entry point subprocess](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/examples/cef_subprocess.cpp#L4)

**Thứ tự đóng.** `MainWindow::beginClose()` gọi `sb_browser_close()`, dẫn đến `CefBrowserHost::CloseBrowser(true)`. Qt tiếp tục poll để CEF gọi `OnBeforeClose()`. Adapter bỏ tham chiếu tới browser và đánh dấu đã đóng. `finishClose()` đợi `sb_browser_is_closed()`, gọi `sb_browser_release()`, rồi gọi `sb_runtime_shutdown()` để chạy `CefShutdown()`. Sau khi Qt event loop kết thúc, deleter `sb_sdk_destroy` giải phóng handle SDK. [Đóng ở Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L152) · [Đóng browser ở adapter](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L65) · [Shutdown runtime](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L97)

### Các API và lớp CEF xuất hiện trong source

| Phạm vi | SDK gọi hoặc sử dụng | CEF gọi lại vào SDK |
| --- | --- | --- |
| Runtime và subprocess | `CefInitialize()`, `CefDoMessageLoopWork()`, `CefShutdown()`, `CefExecuteProcess()`. `CefMainArgs`, `CefSettings`, `CefString` truyền cấu hình. `CefCommandLine::AppendSwitch()` và `AppendSwitchWithValue()` áp dụng cờ theo mode. | `RuntimeApp` kế thừa `CefApp` và `CefBrowserProcessHandler`. Override `GetBrowserProcessHandler()`, `OnBeforeCommandLineProcessing()` và `OnContextInitialized()`. [Runtime](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L13) · [Subprocess](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/examples/cef_subprocess.cpp#L4) |
| Cửa sổ con X11 | `CefWindowInfo::SetAsChild()`, `CefBrowserHost::CreateBrowserSync()`, `CefBrowserSettings`, `CefWindowHandle`, `CefRect`, `CefSize`. Resize lấy XID bằng `GetWindowHandle()`, lấy display bằng `cef_get_xdisplay()` và gọi `NotifyMoveOrResizeStarted()`. `XResizeWindow()` và `XFlush()` thuộc Xlib. | `CefAdapter` triển khai `CefClient` và `CefLifeSpanHandler`. `GetLifeSpanHandler()` trả adapter, `OnAfterCreated()` lưu browser, `OnBeforeClose()` xác nhận đã đóng. `OnBeforePopup()` trả `true` để từ chối mở cửa sổ popup. [Tạo và resize cửa sổ con](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L56) · [Lifecycle handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L65) |
| Cửa sổ CEF độc lập | `CefBrowserView::CreateBrowserView()` và `CefWindow::CreateTopLevelWindow()`. Delegate gọi `SetTitle()`, `AddChildView()`, `CenterWindow()`, `Show()`, `RequestFocus()` và `TryCloseBrowser()`. | `BrowserViewDelegate` kế thừa `CefBrowserViewDelegate`, override `GetBrowserRuntimeStyle()`. `BrowserWindowDelegate` kế thừa `CefWindowDelegate`, override `OnWindowCreated()`, `OnWindowDestroyed()`, `CanClose()`, `GetPreferredSize()` và `GetWindowRuntimeStyle()`. [CEF Views delegates](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L10) |
| Điều hướng, focus, input và đóng | `CefBrowser::GetMainFrame()` → `CefFrame::LoadURL()`. `CanGoBack()` / `GoBack()`, `CanGoForward()` / `GoForward()`, `ReloadIgnoreCache()`. `GetHost()` → `SetFocus()`, `CloseBrowser()`. Các C API chuyển input sang `CefMouseInputEvent`, `CefWheelInputEvent`, `CefKeyboardInputEvent` và gọi `SendMouseEvent()`, `SendWheelEvent()`, `SendKeyboardEvent()`. | Qt client hiện chuyển focus từ widget sang CEF. Các API gửi chuột, cuộn và phím có trong SDK, còn input trực tiếp trong cửa sổ con do Chromium nhận. [Browser C API](../secure-browser-sdk/src/api/browser_api.cpp#L173) · [Focus ở Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L88) |
| Off-Screen Rendering (OSR) | `CefWindowInfo::SetAsWindowless()` chuẩn bị browser OSR. Khi viewport đổi, adapter gọi `NotifyScreenInfoChanged()` nếu đổi tỉ lệ và `WasResized()`. | `CefAdapter` triển khai `CefRenderHandler` và chỉ trả về handler từ `GetRenderHandler()` khi có `on_frame`. `OnPaint()` chuyển buffer BGRA thành frame của view hoặc popup, dùng tọa độ logic từ `OnPopupSize()` khi vẽ popup. [Tạo browser OSR](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L52) · [Callback frame](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L106) |
| Chặn request | `CefRequest::GetURL()` lấy URL và `GetResourceType()` xác định `RT_MAIN_FRAME`. `CefByteReadHandler`, `CefStreamReader::CreateForHandler()` và `CefStreamResourceHandler` tạo phản hồi nội bộ 403. | `CefAdapter` triển khai `CefRequestHandler`, cung cấp `GetRequestHandler()` và `GetResourceRequestHandler()`. `AdBlockRequestHandler` triển khai `CefResourceRequestHandler` với `OnBeforeResourceLoad()` và `GetResourceHandler()`. [Request handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L19) · [Điểm tạo handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L108) |

`CefRefPtr<T>` và `IMPLEMENT_REFCOUNTING(...)` quản lý tham chiếu tới các đối tượng CEF như runtime app, adapter, delegate và resource handler. `BrowserManager` dùng `std::unique_ptr` để quản lý wrapper `sb_browser` của SDK và giữ tối đa một browser trên mỗi instance. Qt giữ handle SDK bằng `std::unique_ptr` với deleter `sb_sdk_destroy`. [Browser wrapper](../secure-browser-sdk/src/browser_manager/browser_manager.h) · [Handle SDK ở Qt](../secure-browser-client-qt/ui/main.cpp#L45)

Ba cặp API hiện có là `sb_runtime_initialize_x11()` / `sb_browser_create_child()` cho cửa sổ con, `sb_runtime_initialize_windowed()` / `sb_browser_create_window()` cho cửa sổ CEF độc lập và `sb_runtime_initialize()` / `sb_browser_create()` cho OSR. `CefAdapter` dùng chung cho ba chế độ. Thiếu định nghĩa hàm ảo `OnPaint()` từng khiến linker của Qt báo lỗi dù Qt dùng cửa sổ con. Sau khi khôi phục callback và cài lại SDK, Qt đã link thành công. [Các mode ở C API](../secure-browser-sdk/src/api/browser_api.cpp#L77) · [Kết quả kiểm tra](task_status.md)

## 2. Đọc, kiểm tra và nạp file rule AdBlock

### File rule đến từ đâu

- **Mặc định của Qt client.** Khi build, `ImportEasyList.cmake` đọc `default-adblock.rules` từ repo rồi ghi `bin/easylist.rules`. Nếu `SB_EASYLIST_SOURCE` trỏ tới file EasyList thô trên máy, script ghép thêm những dòng `||domain^` được hỗ trợ sau khi chuyển chúng thành `block-domain domain` và lọc các blocker có phạm vi chồng với ngoại lệ. SDK đọc file `.rules` đã sinh từ ổ đĩa. [Target tạo rule](../secure-browser-client-qt/CMakeLists.txt#L42) · [Script nhập EasyList](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-client-qt/cmake/ImportEasyList.cmake)
- **File chỉ định lúc chạy.** `--rules <path>` chọn một file `.rules` khác, chẳng hạn `adblock.rules`. `main()` vẫn gọi `sb_adblock_load_rules()` với đường dẫn đã chọn. Hàm public `sb_adblock_load_custom_rules()` cũng chuyển tiếp sang cùng hàm đó. Mỗi lần nạp thành công thay toàn bộ bộ rule đang dùng. [Chọn file ở Qt](../secure-browser-client-qt/ui/main.cpp#L52) · [Hai entry point nạp rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L4)

### Sequence diagram nạp file

```mermaid
sequenceDiagram
    participant Client as Qt main() hoặc client gọi C API
    participant API as sb_adblock_load_rules()
    participant Security as SecurityManager
    participant Engine as AdBlockEngine
    participant Parser as parseRuleFile()
    participant FS as File .rules
    participant Store as RuleStore

    Client->>API: sdk, path, &lineError
    API->>API: Đặt lineError = 0 nếu có, kiểm tra tham số
    alt Thiếu handle hoặc path
        API-->>Client: SB_ERROR_ARGUMENT
    else Tham số hợp lệ
        API->>Security: getAdBlock()
        Security-->>API: Tham chiếu tới AdBlockEngine
        API->>Engine: loadRules(path, lineError)
        Engine->>Parser: parseRuleFile(path, lineError, next)
        Parser->>FS: Mở file và đọc từng dòng
        loop Cho đến EOF hoặc lỗi đầu tiên
            Parser->>Parser: Xử lý BOM, trim, addRule() vào RuleSet tạm
        end
        alt Lỗi mở hoặc đọc file
            Parser-->>Engine: SB_ERROR_IO
            Engine-->>API: SB_ERROR_IO, giữ snapshot cũ
            API-->>Client: SB_ERROR_IO
        else Có dòng sai cú pháp
            Parser-->>Engine: SB_ERROR_RULE và số dòng lỗi
            Engine-->>API: SB_ERROR_RULE, giữ snapshot cũ
            API-->>Client: SB_ERROR_RULE
        else Toàn bộ file hợp lệ
            Parser->>Parser: indexBlockedPrefixes()
            Parser-->>Engine: SB_OK và next
            Engine->>Store: publishSnapshot(move(next))
            Engine-->>API: SB_OK
            API-->>Client: SB_OK
        end
    end
```

### Logic từng bước

1. **Kiểm tra đầu vào C API.** `sb_adblock_load_rules()` đặt `*lineError = 0` nếu client truyền con trỏ. Handle null, `path` null hoặc rỗng trả `SB_ERROR_ARGUMENT`. API lấy engine từ `SecurityManager::getAdBlock()` và chuyển exception C++ phát sinh thành `SB_ERROR_INTERNAL`. [C API nạp rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L4)
2. **Mở file và đếm dòng.** `parseRuleFile()` mở `std::ifstream`, tạo `RuleSet` tạm rồi đọc bằng `std::getline()`. Nó đếm từ dòng 1, kể cả dòng trống và dòng comment, và bỏ UTF-8 BOM ở đầu dòng đầu tiên nếu có. Lỗi mở hoặc lỗi đọc trả `SB_ERROR_IO`. [Đọc file](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp#L69)
3. **Phân tích từng dòng.** `addRule()` bỏ dấu cách, tab và `\r` ở hai đầu. Dòng trống hoặc có ký tự đầu `#` sau khi trim được bỏ qua. Các dòng còn lại tách tại dấu cách hoặc tab đầu tiên để lấy lệnh và giá trị. Lệnh lạ, thiếu giá trị hoặc giá trị sai làm cả lần nạp trả `SB_ERROR_RULE` và số dòng lỗi đầu tiên. [Phân tích dòng](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp#L17)
4. **Chuẩn hóa và lập chỉ mục.** Domain chuyển sang chữ thường ASCII, bỏ một dấu `.` cuối và kiểm tra từng nhãn. URL được phân tích với scheme HTTP hoặc HTTPS, host hợp lệ, port số hợp lệ và authority không chứa userinfo. Khóa URL chuyển scheme và host về chữ thường, bỏ port mặc định, thêm `/` nếu thiếu path và giữ query. Rule URL chứa `#` bị từ chối. Sau khi đọc thành công, parser sắp xếp các prefix, loại trùng và loại prefix đã được một prefix rộng hơn bao phủ. [Chuẩn hóa URL và host](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/url.cpp#L47) · [Lập chỉ mục prefix](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp#L54)
5. **Công bố snapshot.** `AdBlockEngine::loadRules()` chỉ gọi `RuleStore::publishSnapshot()` khi parser trả `SB_OK`. `RuleStore` dùng `std::atomic_store()` để thay `shared_ptr<const RuleSet>` hiện hành. Request đã lấy bộ cũ vẫn giữ bộ đó đến hết lần kiểm tra. File lỗi giữ bộ cũ. File rỗng hoặc chỉ chứa comment là file hợp lệ và thay bộ cũ bằng bộ rỗng. Trong đường khởi động Qt, lỗi nạp làm `main()` in trạng thái và số dòng rồi thoát trước khi gọi CEF. [Engine nạp rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L4) · [Snapshot](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rules.h#L27) · [Xử lý lỗi ở Qt](../secure-browser-client-qt/ui/main.cpp#L52)

| Cú pháp | Cách lưu và đối sánh |
| --- | --- |
| `block-domain ads.example.test` | Lưu host trong tập domain chặn. Khớp chính host và subdomain theo ranh giới dấu `.`. IPv4 khớp chính xác. |
| `allow-domain static.ads.example.test` | Lưu host trong tập domain cho phép. Khớp chính host và subdomain, có ưu tiên cao hơn các rule chặn. |
| `allow-url https://ads.example.test/health` | Lưu khóa URL đã chuẩn hóa trong tập ngoại lệ. Khớp toàn bộ khóa, bao gồm query nếu có. |
| `block-url-prefix https://www.example.test/ads/` | Lưu khóa prefix trong vector đã sắp xếp. Giá trị trong file phải kết thúc bằng `/` và không chứa `?`. Request có query vẫn khớp nếu URL bắt đầu bằng prefix này. |

Các tập băm tự gộp những domain hoặc khóa URL trùng sau chuẩn hóa. Matcher chỉ tạo khóa URL đầy đủ khi snapshot có `allow-url` hoặc `block-url-prefix`. [Cấu trúc `RuleSet`](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rules.h#L13) · [Cách so khớp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp#L26)

### Từ snapshot đến quyết định cho mỗi request

```mermaid
sequenceDiagram
    participant CEF
    participant Adapter as CefAdapter
    participant Handler as AdBlockRequestHandler
    participant Engine as AdBlockEngine
    participant Store as RuleStore
    participant Matcher as matchRequest()

    CEF->>Adapter: GetResourceRequestHandler()
    Adapter-->>CEF: Handler mới cho request
    CEF->>Handler: OnBeforeResourceLoad(request)
    Handler->>Engine: checkRequest(request.GetURL()) qua SecurityManager
    alt AdBlock đang bật
        Engine->>Store: getSnapshot()
        Store-->>Engine: Tham chiếu tới snapshot RuleSet bất biến
        Engine->>Matcher: So khớp URL với snapshot
        Matcher-->>Engine: ALLOW hoặc BLOCK
    else AdBlock đang tắt
        Engine->>Engine: Chọn ALLOW
    end
    Engine->>Engine: Tăng một bộ đếm tương ứng
    Engine-->>Handler: Quyết định
    alt ALLOW
        Handler-->>CEF: RV_CONTINUE
    else BLOCK tài nguyên phụ
        Handler-->>CEF: RV_CANCEL
    else BLOCK main frame và tạo được trang nội bộ
        Handler-->>CEF: RV_CONTINUE với phản hồi nội bộ đã chuẩn bị
        CEF->>Handler: GetResourceHandler()
        Handler-->>CEF: Trả trang HTML 403 nội bộ
    end
```

**Thứ tự xét rule khi bật AdBlock** là `allow-url` khớp chính xác → `allow-domain` → `block-domain` → `block-url-prefix` → mặc định `ALLOW`. Thứ tự các dòng trong file không thay đổi độ ưu tiên này. URL request mà parser không nhận diện được, như `about:blank`, được matcher cho qua. Khi cần so khớp URL, matcher bỏ fragment của request và dùng `upper_bound()` để tìm prefix ứng viên trong vector đã lập chỉ mục. [So khớp và ưu tiên rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp#L26) · [Tạo khóa URL](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/url.cpp#L83)

**Ví dụ.** Với bốn dòng rule trong bảng, `https://img.ads.example.test/banner.png` bị chặn theo domain, `https://static.ads.example.test/banner.png` được cho qua theo ngoại lệ domain, `https://ads.example.test/health` được cho qua theo ngoại lệ URL và `https://www.example.test/ads/banner.png?v=1` bị chặn theo prefix. Nếu lần nạp tiếp theo có lỗi ở dòng 2, các quyết định trên vẫn dùng snapshot cũ. [Matcher](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp#L26) · [Publish snapshot sau khi nạp thành công](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L4)

Qt gọi C API để nạp rule, bật/tắt và đọc thống kê. Callback request đã nằm bên trong SDK nên gọi engine qua `SecurityManager` trực tiếp. `checkRequest()` đọc snapshot từ bộ nhớ khi AdBlock bật, bỏ qua matcher khi tắt, rồi tăng một bộ đếm `Allowed` hoặc `Blocked`. Với main frame bị chặn, nhánh `RV_CONTINUE` đi cùng handler 403 nội bộ nên CEF dùng phản hồi cục bộ thay cho mạng. Nếu có exception trước khi xác định `BLOCK`, handler cho request đi tiếp. Nếu đã xác định `BLOCK` nhưng gặp lỗi khi dựng phản hồi, handler trả `RV_CANCEL`. [Engine kiểm tra và đếm](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L13) · [Nối công tắc và thống kê ở Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L50) · [Xử lý phản hồi ở CEF](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L19)
