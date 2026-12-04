# Thiết kế luồng Secure Browser AdBlock

> Tài liệu này đối chiếu kiến trúc của bản App Qt/CEF tích hợp AdBlock tại commit `982f72c`. Bước xây dựng App hiện tại được ghi trong [Nhúng Chromium và điều hướng](embeddedUI.md).

## Sơ đồ PlantUML

[HLD tổng quan](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/overview-hld.pu) mô tả luồng giữa `secure-browser-sdk` và `secure-browser-app` trong bản tích hợp CEF. Mỗi file LLD chứa một class diagram và một sequence diagram.

| Thành phần | HLD | LLD |
|---|---|---|
| SDK | [Kiến trúc SDK](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/sdk/hld.puml) | [Vòng đời instance](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/sdk/lifecycle.puml), [nạp rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/sdk/rule-loading.puml), [đánh giá request](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/sdk/request-matching.puml), [bật/tắt và thống kê](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/sdk/adblock-state.puml) |
| App | [Kiến trúc app](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/app/hld.pu) | [Khởi động và đóng](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/app/lifecycle.puml), [điều hướng, resize và popup](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/app/navigation.puml), [adapter request](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/app/request-filtering.puml), [điều khiển AdBlock](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/docs/architecture/app/adblock-controls.puml) |

Chạy PlantUML từ thư mục gốc của checkout `982f72c` để render cả bộ sơ đồ.

```bash
plantuml -tsvg "docs/architecture/**/*.puml" \
  docs/architecture/overview-hld.pu docs/architecture/app/hld.pu
```

## Kiến trúc

```mermaid
flowchart TB
    subgraph APP["secure-browser-app"]
        Entry["ui/main.cpp · Điểm vào"]
        UI["MainWindow · Qt 6"]
        Browser["BrowserSession"]
        CEF["CefRuntime · CEF / Chromium"]
        Bridge["BrowserClient · RequestBridge"]
        Session["sdk::Session · Sở hữu handle"]
        Adapter["sdk::AdBlock · Gọi C API"]
        Entry --> UI
        Entry --> Session
        UI --> Browser
        Browser --> CEF
        CEF --> Bridge
        Bridge --> Adapter
        Session -->|"Sở hữu adapter"| Adapter
        UI -->|"Bật/tắt, nạp rule, đọc thống kê"| Adapter
    end
    subgraph SDK["secure-browser-sdk"]
        API["Public C API"]
        Core["sb_sdk · Instance"]
        Engine["AdBlockEngine"]
        Matcher["Parser · Matcher · URL"]
        Rules["RuleStore · Snapshot bất biến"]
        Stats["Bộ đếm atomic"]
        API --> Core
        Core --> Engine
        Engine --> Matcher
        Engine --> Rules
        Engine --> Stats
    end
    Session -->|"Tạo và hủy handle"| API
    Adapter -->|"Các hàm sb_adblock_*"| API
```

## Đối chiếu với mục 4 của req.md

Sơ đồ yêu cầu mô tả cả hệ thống dự kiến. Bản demo hiện thực hóa đường đi của AdBlock, từ giao diện Qt và callback CEF đến C API và engine. Hai phần nằm trong cùng workspace và có thể build độc lập. [Mục 4. Kiến trúc hệ thống](../rule_coding/req.md#4-kiến-trúc-hệ-thống)

### Scope của Secure Browser Application

| Khối trong sơ đồ | Scope trong code hiện tại |
|---|---|
| **User → Qt 6 UI** | Form định nghĩa thanh địa chỉ, nút điều hướng, nút AdBlock, vùng hiển thị Chromium và nhãn thống kê. `MainWindow` nhận thao tác Qt, kiểm tra URL nhập, gọi `BrowserSession` để điều hướng và gọi `sdk::AdBlock` để điều khiển bộ lọc. Kết quả điều hướng và lỗi tải được đưa trở lại widget qua callback. [mainwindow.ui](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/ui/mainwindow.ui) · [mainwindow.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/ui/mainwindow.cpp#L14) |
| **Điểm vào App** | `main()` xử lý đường vào của tiến trình CEF. `runBrowser()` tạo `QApplication`, chọn `--url` và `--rules`, tạo SDK session, rồi nối `BrowserSession` với `MainWindow`. Timer bơm message loop. Cùng scope này giữ SDK sống đến sau `CefShutdown()`. [ui/main.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/ui/main.cpp#L21) |
| **Browser Manager** | `BrowserSession` giữ `CefBrowser` và `BrowserClient` cho một browser nhúng. Nó tạo cửa sổ con từ native handle do Qt cung cấp, xử lý điều hướng, resize X11 và đóng browser. Demo hiện dùng một phiên browser. [browser_session.h](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/browser/browser_session.h) · [browser_session.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/browser/browser_session.cpp#L29) |
| **CEF / Chromium** | Chromium là engine ngoài App. `CefRuntime` cấu hình profile, assets và locale, khởi tạo CEF và báo khi context sẵn sàng. CMake tìm gói CEF, build wrapper và tạo symlink cho tài nguyên cạnh executable. [cef_runtime.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/runtime/cef_runtime.cpp) · [cef.cmake](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cmake/cef.cmake) |
| **CEF-SDK Integration Bridge · Điểm nhận callback** | `BrowserClient` triển khai callback vòng đời, địa chỉ, lỗi tải, popup và tạo resource request handler. `GetResourceRequestHandler()` gọi factory trong `cef/integration/` và truyền initiator. [browser_client.h](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/client/browser_client.h) · [browser_client.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/client/browser_client.cpp#L29) |
| **CEF-SDK Integration Bridge · Xử lý request** | `RequestBridge` lấy URL, initiator và loại tài nguyên, gọi `sdk::AdBlock`, ghi log host và áp dụng kết quả lên CEF. Tài nguyên bị chặn nhận `RV_CANCEL`. Trang chính bị chặn nhận trang 403 nội bộ qua `GetResourceHandler()`. [cef_request_adapter.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/integration/cef_request_adapter.cpp#L33) |
| **SDK Manager** | `sdk::Session` sở hữu một opaque handle bằng `unique_ptr`. Session gọi `sb_sdk_create()` và `sb_sdk_destroy()`, đồng thời sở hữu adapter `sdk::AdBlock`. UI và CEF mượn tham chiếu adapter trong vòng đời session. [session.h](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/sdk/session.h) · [session.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/sdk/session.cpp#L14) |
| **SDK Manager · Adapter tính năng** | `sdk::AdBlock` dựng `sb_request_t`, ánh xạ kiểu tài nguyên và gọi `sb_adblock_*`. Nó trả về kết quả ở dạng mà App dùng, chẳng hạn kết quả nạp rule và số dòng lỗi, bộ đếm chặn hoặc quyết định boolean. File rule mặc định cũng thuộc App. CMake chép file này cạnh executable. [adblock.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/sdk/adblock/adblock.cpp#L25) · [adblock.rules](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/sdk/adblock/adblock.rules) · [CMake App](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/CMakeLists.txt) |

### Scope của Secure Browser SDK

| Khối trong sơ đồ | Scope trong code hiện tại |
|---|---|
| **Public C API** | `secure_browser.h` khai báo opaque handle, cấu hình lúc tạo và mã lỗi. `adblock.h` khai báo request, quyết định, thống kê và hàm AdBlock. File triển khai dưới `src/api/` kiểm tra tham số và chuyển lời gọi tới engine. Các thao tác có thể ném exception như tạo instance, nạp rule và kiểm tra request ánh xạ lỗi sang `SB_ERROR_INTERNAL`. [secure_browser.h](../secure-browser-sdk/include/secure_browser/secure_browser.h) · [adblock.h](../secure-browser-sdk/include/secure_browser/adblock.h) · [src/api/](../secure-browser-sdk/src/api/) |
| **SDK Core** | `struct sb_sdk` là định nghĩa riêng của handle `sb_sdk_t`. Nó sở hữu trực tiếp `AdBlockEngine`. Đây là nơi chứa trạng thái của từng instance trong phạm vi demo. [sdk_instance.h](../secure-browser-sdk/src/sdk_instance.h) |
| **Configuration Manager** | Trách nhiệm hiện nằm ở cấu hình khởi tạo `sb_sdk_config_t.enable_adblock`, cách xử lý mặc định trong `sb_sdk_create()`, cờ atomic `m_isEnabled` và thao tác `loadRules()` trong engine. Cấu hình hiện có phạm vi một instance, với AdBlock bật mặc định khi App truyền `nullptr`. [sdk_api.cpp](../secure-browser-sdk/src/api/sdk_api.cpp#L6) · [engine.h](../secure-browser-sdk/src/adblock/engine.h#L17) |
| **Security Modules · AdBlock Engine** | `AdBlockEngine` điều phối nạp rule và đánh giá request. `parseRuleFile()` kiểm tra cú pháp và dựng bộ rule. `matchRequest()` xét URL ngoại lệ, domain ngoại lệ và domain chặn. `parseUrl()` và `normalizeHost()` chuẩn hóa dữ liệu cho parser và matcher. [engine.cpp](../secure-browser-sdk/src/adblock/engine.cpp) · [rule_parser.cpp](../secure-browser-sdk/src/adblock/rule_parser.cpp#L46) · [rule_matcher.cpp](../secure-browser-sdk/src/adblock/rule_matcher.cpp#L22) · [url.cpp](../secure-browser-sdk/src/adblock/url.cpp#L83) |
| **Rule Store** | `RuleStore` giữ `shared_ptr<const RuleSet>` và trao đổi snapshot bằng các hàm atomic. Mỗi request giữ snapshot đã lấy trong lúc so khớp. Engine công bố bộ mới sau khi parse thành công, nên lỗi khi nạp giữ lại bộ hiện hành. [rules.h](../secure-browser-sdk/src/adblock/rules.h#L12) · [engine.cpp](../secure-browser-sdk/src/adblock/engine.cpp#L4) |
| **Statistics** | Hai bộ đếm `blocked` và `allowed` là atomic thuộc `AdBlockEngine` của từng handle. Mỗi lượt đánh giá thành công tăng một bộ đếm, kể cả lượt được cho phép khi AdBlock tắt. C API trả cả hai số. UI lấy và hiển thị riêng `blocked` mỗi 200 ms. [engine.cpp](../secure-browser-sdk/src/adblock/engine.cpp#L13) · [adblock.h](../secure-browser-sdk/include/secure_browser/adblock.h#L22) · [mainwindow.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/ui/mainwindow.cpp#L72) |
| **Tracker Protection, Script Blocker, Cookie Control** | Các module này thuộc phạm vi thiết kế mở rộng của SDK. Hiện AdBlock nhận cả initiator và loại tài nguyên trong `sb_request_t`. Matcher hiện tại quyết định dựa trên URL đích và rules AdBlock. [adblock.h](../secure-browser-sdk/include/secure_browser/adblock.h#L10) · [rule_matcher.cpp](../secure-browser-sdk/src/adblock/rule_matcher.cpp#L22) |
| **Popup Blocker** | Module policy trong SDK thuộc phạm vi mở rộng. Hành vi popup hiện tại nằm ở `BrowserClient::OnBeforePopup()`, trả `true` để hủy popup và giữ App một cửa sổ. [browser_client.cpp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/client/browser_client.cpp#L20) |

### Các đường biên khi sửa code

- **Đổi UI, lệnh điều hướng hoặc vòng đời Chromium.** Sửa widget và signal trong `ui/`, thao tác browser trong `cef/browser/`, callback trong `cef/client/` hoặc cấu hình CEF trong `cef/runtime/`.
- **Đổi cách CEF thi hành quyết định.** Sửa `cef/integration/` để thay đổi ánh xạ request, log host hoặc cách trả trang bị chặn. Thao tác gọi Public C API nằm trong `cef/sdk/`.
- **Đổi rule nào khớp và khi nào phải chặn.** Sửa parser, matcher và engine trong `secure-browser-sdk/src/adblock/`. Bộ rule được đóng gói cùng App nằm trong `cef/sdk/adblock/adblock.rules`.
- **Đổi hợp đồng gọi giữa App và SDK.** Đối chiếu public headers, phần triển khai `src/api/` và adapter của App. Khi build App độc lập, CMake tìm package qua `find_package(SecureBrowser)` và liên kết `SecureBrowser::static`. SDK cung cấp cả `SecureBrowser::static` và `SecureBrowser::shared`. [CMake App](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/CMakeLists.txt) · [CMake SDK](../secure-browser-sdk/CMakeLists.txt)

Hai đường gọi đến C API dùng chung một handle. Luồng từ UI đi qua adapter để nạp rule, bật/tắt và đọc số liệu. Luồng từ CEF đi qua request bridge rồi qua cùng adapter để đánh giá request. `sdk::Session` là chủ sở hữu handle phía App, còn `sb_sdk` là chủ sở hữu engine và trạng thái phía SDK.

Test C kiểm tra hành vi qua Public C API và được chạy với cả thư viện tĩnh lẫn động. Test C++ kiểm tra nhiều luồng đọc request song song với nạp rule và đổi cờ bật/tắt. Luồng Qt → CEF → SDK được kiểm tra riêng qua UI. [Test C API](../secure-browser-sdk/tests/adblock_test.c) · [Test đồng thời](../secure-browser-sdk/tests/concurrency_test.cpp) · [Kiểm tra App trên UI](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/README.md#4-kiểm-thử)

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

App khởi động với `about:blank` hoặc URL chỉ định qua `--url`. Để kiểm tra luồng tích hợp, nạp rule thử nghiệm và đối chiếu trang được hiển thị, log host và bộ đếm sau mỗi lần bật hoặc tắt AdBlock. [Các bước thử trên UI](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/README.md#4-kiểm-thử)

Tài liệu CEF tham chiếu [CefResourceRequestHandler](https://cef-builds.spotifycdn.com/docs/154.0/classCefResourceRequestHandler.html) và [CEF Automated Builds](https://cef-builds.spotifycdn.com/index.html).

## Điểm tích hợp Popup Blocker

1. Khai báo API popup trong public header mới, kiểm tra tham số tại `src/api` và đặt policy trong module `src/popup` của SDK. Instance có thể sở hữu module trực tiếp. Dùng API cấu hình riêng để giữ layout của `sb_sdk_config_t`. [Public headers](../secure-browser-sdk/include/secure_browser) · [SDK instance](../secure-browser-sdk/src/sdk_instance.h)
2. Thêm adapter gọi C API trong `cef/sdk/popup/` theo mẫu `cef/sdk/adblock/`. Tạo adapter trong `sdk::Session` và truyền tham chiếu cho callback cần dùng. Session dùng một handle cho các tính năng và sống đến sau `CefShutdown()`. [Adapter AdBlock](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/sdk/adblock/adblock.cpp) · [SDK session](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/sdk/session.h)
3. Nối `BrowserClient::OnBeforePopup()` trong `cef/client/` với adapter popup trong `cef/integration/`. Thu thập URL frame nguồn, URL đích, cờ thao tác người dùng và kiểu mở cửa sổ, rồi ánh xạ kết quả SDK sang hành động CEF. Callback hiện tại hủy popup để giữ vòng đời của demo một cửa sổ. [CEF callback](https://github.com/vobinhan/secure-browser-adblock-demo/blob/982f72c93a93015c156df46d9cb731cbaec6f785/secure-browser-app/cef/client/browser_client.cpp)
4. Kiểm tra policy qua C API trên thư viện tĩnh và động với popup từ thao tác người dùng, popup tự động và input thiếu. Khi kiểm tra luồng tích hợp, dùng trang có hành vi mở popup đã biết để đối chiếu hành động của CEF. [Mẫu test C API](../secure-browser-sdk/tests/adblock_test.c)
