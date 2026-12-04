Yêu cầu: 
-Xây dựng bộ sdk cho ứng dụng secure browser dựa trên nhân chromium đáp ứng các tính năng ads block, chặn popup, cookies, tracker/script blocker... (tập trung vào tính năng ads block để demo trước).
-Xây dựng ứng dụng secure browser cho bản demo.
-Yêu cầu của SDK: có lớp API thuần C, build ra thư viện tĩnh/động, hoạt động được đa nền tảng, dễ triển khai mở rộng tính năng.


# Secure Browser SDK và ứng dụng demo AdBlock

## 1. Mục tiêu và phạm vi

- Xây dựng Secure Browser SDK cho trình duyệt dựa trên Chromium. Bản demo tập trung vào AdBlock. Thiết kế SDK bao gồm các điểm mở rộng cho Tracker Protection, Script Blocker, Cookie Control và Popup Blocker.
- Xây dựng ứng dụng Secure Browser để trình diễn tính năng AdBlock.
- SDK cung cấp API thuần C, build thành thư viện tĩnh và động, hỗ trợ nhiều nền tảng và có cấu trúc để bổ sung tính năng.

### Yêu cầu của bản demo đầu tiên

- Mở website bằng Chromium.
- SDK có thể khởi tạo và giải phóng.
- Nạp danh sách AdBlock rules.
- Kiểm tra URL request.
- Chặn request quảng cáo.
- Cho phép request bình thường.
- Bật/tắt AdBlock.
- Thống kê số request bị chặn.
- Hiển thị số liệu trên Browser UI.

## 2. Yêu cầu phi chức năng

| Yêu cầu | Phân tích |
|---|---|
| C API | Public header sử dụng C-compatible types, không expose C++ class/STL |
| Static library | Build ra `.a` trên Linux, `.lib` trên Windows |
| Shared library | Build ra `.so` trên Linux, `.dll` trên Windows, `.dylib` trên macOS |
| Cross-platform | Thiết kế portable, tách platform-specific code |
| Performance | Kiểm tra URL nhanh, không đọc file hoặc parse rules trên mỗi request |
| Thread safety | Xử lý nhiều request đồng thời từ browser |
| Extensibility | Có thể thêm tracker, cookie, popup mà không phá vỡ API cũ |
| Maintainability | Phân chia module, interface và test độc lập |
| Packaging | Có CMake install/export, versioning và public headers |
| Reliability | Không crash browser khi SDK lỗi hoặc gặp input không hợp lệ |

Lưu ý: Cross-platform ở đây là khả năng build SDK trên nhiều hệ điều hành. CEF/Chromium binary và cách tích hợp browser có thể có yêu cầu riêng theo từng nền tảng.

## 3. Kiến trúc mã nguồn đề xuất

Dự án gồm hai repo độc lập.

```text
secure-browser-project/
│
├── secure-browser-sdk/
│
└── secure-browser-app/
```

### 3.1. Repo `secure-browser-sdk`

Chịu trách nhiệm xử lý logic bảo mật.

```text
secure-browser-sdk/
│
├── include/
│   └── secure_browser/
│       ├── secure_browser.h
│       ├── adblock.h
│       ├── tracker.h
│       ├── script_blocker.h
│       ├── cookies.h
│       └── popup.h
│
├── src/
│   ├── api/
│   ├── core/
│   ├── common/
│   ├── adblock/
│   ├── tracker/
│   ├── script_blocker/
│   ├── cookies/
│   ├── popup/
│   └── platform/
│
├── tests/
│   ├── unit/
│   ├── integration/
│   └── performance/
│
├── examples/
│
├── cmake/
│
├── docs/
│
└── CMakeLists.txt
```

### 3.2. Repo `secure-browser-app`

Chịu trách nhiệm hiển thị giao diện và tích hợp browser engine.

```text
secure-browser-app/
│
├── app/
│   ├── main.cpp
│   ├── application/
│   ├── browser/
│   ├── ui/
│   └── settings/
│
├── cef/
│   ├── client/
│   ├── handlers/
│   └── integration/
│
├── sdk/
│   └── sdk_manager/
│
├── resources/
│
├── tests/
│
├── CMakeLists.txt
│
└── README.md
```

### 3.3. Công nghệ đề xuất

| Thành phần | Công nghệ |
|---|---|
| SDK implementation | C++17 |
| SDK public API | C |
| Build system | CMake |
| Browser engine | Chromium thông qua CEF |
| Desktop UI | Qt 6 |
| Unit testing | GoogleTest |
| Memory debugging | ASan |
| Thread debugging | TSan |
| Static analysis | clang-tidy |
| Version control | Git |

## 4. Kiến trúc hệ thống

```mermaid
flowchart TB
    User[User]

    subgraph APP["Secure Browser Application"]
        UI[Qt 6 UI]
        Browser[Browser Manager]
        CEF[CEF / Chromium]
        Bridge[CEF-SDK Integration Bridge]
    end

    subgraph SDK["Secure Browser SDK"]
        API[Public C API]
        Core[SDK Core]
        Config[Configuration Manager]

        subgraph Security["Security Modules"]
            AdBlock[AdBlock Engine]
            Tracker[Tracker Protection]
            Script[Script Blocker]
            Cookie[Cookie Control]
            Popup[Popup Blocker]
        end

        Rules[Rule Store]
        Stats[Statistics]
    end

    User --> UI
    UI --> Browser
    Browser --> CEF
    CEF --> Bridge
    Bridge --> API
    API --> Core
    Core --> Config
    Core --> AdBlock
    Core --> Tracker
    Core --> Script
    Core --> Cookie
    Core --> Popup
    AdBlock --> Rules
    Tracker --> Rules
    AdBlock --> Stats
    Tracker --> Stats
```

```mermaid
flowchart TB
    User["Người dùng"]

    subgraph APP["Secure Browser Application"]
        Entry["main.cpp · Khởi động App và bơm vòng lặp CEF"]

        subgraph UI["1. Qt 6 UI · ui/"]
            Form["mainwindow.ui · Form Qt Designer"]
            MainWindow["MainWindow · Signal/slot và cập nhật UI"]
            Toolbar["Thanh địa chỉ · Back · Forward · Reload"]
            BrowserView["browserView · QFrame chứa cửa sổ Chromium"]
            AdBlockUI["Điều khiển AdBlock · Bật/tắt, nạp rule, thống kê"]

            Form --> Toolbar
            Form --> BrowserView
            Form --> AdBlockUI
            Toolbar --> MainWindow
        end

        subgraph Browser["2. Browser Manager · cef/browser/ và cef/client/"]
            Session["BrowserSession · Tạo và giữ một CefBrowser"]
            Navigation["Điều hướng · LoadURL, GoBack, GoForward, Reload"]
            WindowLifecycle["Cửa sổ browser · Tạo, resize và đóng"]
            Client["BrowserClient · Điểm nhận callback từ CEF"]

            Session --> Navigation
            Session --> WindowLifecycle
            Session --> Client
        end

        subgraph CEF["3. CEF / Chromium"]
            Runtime["CefRuntime · Cấu hình và khởi tạo CEF"]
            Host["CefBrowserHost · Tạo và điều khiển browser"]
            Engine["Chromium · Tải trang, chạy JavaScript, render"]
            ChildWindow["Cửa sổ Chromium con · X11 / XWayland"]
            Network["Callback mạng · GetResourceRequestHandler và OnBeforeResourceLoad"]

            Runtime -->|"CEF sẵn sàng"| Host
            Host --> Engine
            Engine --> ChildWindow
            Engine --> Network
        end

        subgraph Bridge["4. CEF-SDK Integration Bridge · phần nối AdBlock"]
            RequestBridge["RequestBridge · Đọc URL, initiator và loại tài nguyên"]
            AdBlockAdapter["sdk::AdBlock · Tạo sb_request_t và gọi C API"]
            SdkSession["sdk::Session · Sở hữu sb_sdk_t"]
            Action["Ánh xạ quyết định · Cho tải, hủy tài nguyên hoặc trả trang 403"]

            RequestBridge -.-> AdBlockAdapter
            AdBlockAdapter -.-> Action
            SdkSession -.->|"Cấp handle cho adapter"| AdBlockAdapter
        end

        Entry --> Runtime
        Entry --> MainWindow
        Entry -.-> SdkSession
        MainWindow -->|"Lệnh điều hướng và đóng"| Session
        BrowserView -->|"winId và kích thước qua MainWindow"| Session
        WindowLifecycle -->|"SetAsChild, tạo và đóng browser"| Host
        WindowLifecycle -->|"XResizeWindow"| ChildWindow
        Navigation --> Engine
        ChildWindow -->|"Hiển thị bên trong"| BrowserView
        Engine -->|"Đổi URL và trạng thái tải"| Client
        Host -->|"Callback đóng browser"| Client
        Client -->|"Cập nhật trạng thái UI"| MainWindow
        Network -.->|"CEF hỏi handler qua BrowserClient"| Client
        Client -.->|"Cung cấp resource handler"| RequestBridge
        Action -.->|"CEF thực thi quyết định"| Engine
        AdBlockUI -.->|"Bật/tắt, nạp rule, đọc thống kê"| AdBlockAdapter
    end

    subgraph SDK["Secure Browser SDK"]
        API["Public C API"]
        Core["SDK Core"]
        Config["Configuration Manager"]

        subgraph Security["Security Modules"]
            AdBlock["AdBlock Engine"]
            Tracker["Tracker Protection"]
            Script["Script Blocker"]
            Cookie["Cookie Control"]
            Popup["Popup Blocker"]
        end

        Rules["Rule Store"]
        Stats["Statistics"]

        API --> Core
        Core --> Config
        Core --> AdBlock
        Core --> Tracker
        Core --> Script
        Core --> Cookie
        Core --> Popup
        AdBlock --> Rules
        Tracker --> Rules
        AdBlock --> Stats
        Tracker --> Stats
    end

    User --> Toolbar
    User --> AdBlockUI
    SdkSession -.->|"sb_sdk_create / sb_sdk_destroy"| API
    AdBlockAdapter -.->|"Các hàm sb_adblock_*"| API
```
```mermaid
flowchart TB
    User["Người dùng"]

    subgraph APP["Secure Browser Application"]
        subgraph UI["1. Qt 6 UI"]
            Toggle["MainWindow · Nút bật/tắt AdBlock"]
        end

        subgraph Browser["2. Browser Manager"]
            Session["BrowserSession · Điều hướng"]
            Client["BrowserClient · Nhận callback CEF"]
        end

        subgraph CEF["3. CEF / Chromium"]
            Chromium["Chromium · Tải trang và tài nguyên"]
        end

        subgraph Bridge["4. CEF-SDK Integration Bridge"]
            RequestBridge["RequestBridge · Chuyển request và áp dụng quyết định"]
            AdBlockAdapter["sdk::AdBlock · Gọi Public C API"]
        end
    end

    subgraph SDK["Secure Browser SDK"]
        API["Public C API"]
        Core["SDK Core · sb_sdk"]
        Config["Configuration Manager"]

        subgraph Security["Security Modules"]
            AdBlock["AdBlock Engine"]
            Tracker["Tracker Protection"]
            Script["Script Blocker"]
            Cookie["Cookie Control"]
            Popup["Popup Blocker"]
        end

        Rules["Rule Store"]
        Stats["Statistics"]
    end

    User -->|"[1] Bật hoặc tắt"| Toggle
    Toggle -->|"[1] setEnabled"| AdBlockAdapter
    Toggle -->|"[1] Reload sau khi đổi trạng thái"| Session
    Session -->|"[1] ReloadIgnoreCache"| Chromium

    Chromium -->|"[2] GetResourceRequestHandler"| Client
    Client -->|"[2] Cung cấp handler cho CEF"| RequestBridge
    RequestBridge -->|"[2] Kiểm tra URL request"| AdBlockAdapter

    AdBlockAdapter -->|"[1] sb_adblock_set_enabled<br/>[2] sb_adblock_check_request"| API
    API -->|"[1, 2] Chuyển lệnh đến SDK instance"| Core
    Core -->|"[1] Đổi cờ bật/tắt<br/>[2] Đánh giá request"| AdBlock

    AdBlock -->|"[2] Đọc rule khi đang bật"| Rules
    AdBlock -->|"[2] Tăng bộ đếm"| Stats
    AdBlock -.->|"[2] ALLOW hoặc BLOCK qua Core và C API"| AdBlockAdapter
    AdBlockAdapter -.->|"[2] Trả quyết định"| RequestBridge
    RequestBridge -.->|"[2] Cho tải, hủy hoặc trả trang 403 nội bộ"| Chromium
```
### 4.1. Phân chia trách nhiệm

| Component | Trách nhiệm |
|---|---|
| Qt UI | Hiển thị browser toolbar, tabs, settings, statistics |
| Browser Manager | Quản lý browser instances và navigation |
| CEF | Thực thi browser engine, gửi network requests |
| CEF-SDK Bridge | Chuyển request từ CEF thành input cho SDK |
| Public C API | Interface giao tiếp giữa app và SDK |
| SDK Core | Quản lý module và configuration |
| AdBlock Engine | Phân tích rules và quyết định allow/block |
| Rule Store | Lưu và tra cứu rules |
| Statistics | Thống kê số request bị chặn |

### 4.2. Nguyên tắc thiết kế

- **SDK Core độc lập với Chromium và Qt.** SDK đánh giá chính sách. CEF gửi request và thực thi quyết định SDK trả về.

- **Public C API là giao diện tích hợp.** Ứng dụng gọi API bằng C hoặc C++ qua public headers.

- CEF Adapter nằm trong tầng tích hợp của ứng dụng.

## 5. Thiết kế tổng thể (HLD)

### 5.1. Secure Browser SDK

```mermaid
flowchart TB
    A["Application Layer – Secure Browser / Other Applications"]
    B["Public API Layer – C API"]
    C["Core Layer – SDK Context / Config / Module Manager"]
    D["Security Engine Layer – AdBlock / Tracker / Cookie / Popup"]
    E["Infrastructure Layer – Rule Store / URL Parser / Logger / Statistics"]

    A --> B
    B --> C
    C --> D
    D --> E
```

Layer 1 – Public API: Đây là giao diện duy nhất mà ứng dụng bên ngoài sử dụng.
Nhiệm vụ:
- Khởi tạo SDK.
- Giải phóng SDK.
- Cấu hình các tính năng.
- Nạp rules.
- Kiểm tra request.
- Lấy statistics.

Layer 2 – Core: Quản lý vòng đời và trạng thái của SDK.
Nhiệm vụ:
- Quản lý SDK instance.
- Quản lý cấu hình chung.
- Khởi tạo các module.
- Bật/tắt module.
- Quản lý trạng thái và lỗi.

**Ví dụ về lớp nội bộ `SDKContext`**

```cpp
class SDKContext {
public:
    bool initialize();
    void shutdown();

private:
    std::unique_ptr<AdBlockEngine> adblock_;
    std::unique_ptr<TrackerEngine> tracker_;
    std::unique_ptr<ScriptBlockerEngine> script_blocker_;
    std::unique_ptr<CookieEngine> cookies_;
    std::unique_ptr<PopupEngine> popup_;
};
```

`SDKContext` là lớp nội bộ của SDK.

Layer 3 – Security Engine
Mỗi tính năng có một engine riêng. Các engine không nên phụ thuộc lẫn nhau trực tiếp nếu không cần thiết.

```text
security/
├── adblock/
├── tracker/
├── script_blocker/
├── cookies/
└── popup/
```

Ví dụ:
- AdBlock sử dụng filter rules.
- Tracker Protection sử dụng tracker domain database và policy riêng.
- Cookie Control xử lý cookie policy.
- Popup Blocker xử lý chính sách tạo popup/new window.

Layer 4 – Infrastructure
Các thành phần dùng chung. Đây là nơi đặt các chức năng có thể tái sử dụng giữa nhiều module.:

```text
common/
├── url_parser/
├── rule_store/
├── logger/
├── statistics/
├── error/
└── thread/
```

### 5.2. Ứng dụng Secure Browser

Ứng dụng gồm bốn phân hệ.

```mermaid
flowchart TB
    UI["Presentation Layer – Qt 6"]
    BM["Browser Management – Tabs / Navigation / Lifecycle"]
    BI["Browser Integration – CEF Handlers / Request Bridge"]
    SM["SDK Integration – SDK Manager / C API Wrapper"]

    UI --> BM
    BM --> BI
    BI --> SM
```

| Subsystem | Nhiệm vụ |
|---|---|
| Presentation | Toolbar, address bar, tabs, settings |
| Browser Management | Quản lý browser, navigation, lifecycle |
| Browser Integration | Tích hợp CEF, xử lý request callback |
| SDK Integration | Khởi tạo SDK, gọi C API, quản lý SDK instance |

Lưu ý: Browser Integration và SDK Integration là hai thành phần độc lập. CEF không nên gọi trực tiếp vào các class C++ nội bộ của SDK

### 5.3. Luồng xử lý AdBlock

Điểm kỹ thuật cần lưu ý: CEF có callback CefResourceRequestHandler::OnBeforeResourceLoad() cho phép can thiệp request trước khi tải. Callback này có thể chạy trên IO thread. Khi block, CEF adapter có thể trả về RV_CANCEL; khi allow, trả về RV_CONTINUE.

```mermaid
sequenceDiagram
    participant C as Chromium/CEF
    participant B as CEF Bridge
    participant A as SDK C API
    participant E as AdBlock Engine
    participant R as Rule Store

    Note over C: Người dùng mở website
    C->>B: Network request
    B->>A: Check request
    A->>E: Evaluate request
    E->>R: Find matching rule
    R-->>E: Matching result
    E-->>A: ALLOW / BLOCK
    A-->>B: Decision
    alt BLOCK
        B-->>C: Cancel request
    else ALLOW
        B-->>C: Continue request
    end
    Note over C: Chromium hiển thị trang
```

## 6. Thiết kế chi tiết (LLD)

### 6.1. AdBlock Engine

```mermaid
flowchart TB
    API["AdBlock C API"]

    API --> Engine["AdBlockEngine"]

    Engine --> Parser["RuleParser"]
    Engine --> Matcher["RuleMatcher"]
    Engine --> Store["RuleStore"]
    Engine --> Stats["AdBlockStatistics"]

    Parser --> Rule["FilterRule"]
    Store --> Rule
    Matcher --> Rule
```

### 6.2. Public C API

Đây là phần quan trọng nhất của SDK vì yêu cầu bắt buộc có API thuần C.

```text
include/secure_browser/
├── secure_browser.h
├── adblock.h
├── tracker.h
├── script_blocker.h
├── cookies.h
└── popup.h
```

### 6.3. CEF Adapter

CEF Adapter nằm ở tầng tích hợp browser, không xử lý thuật toán AdBlock.

```mermaid
classDiagram
    class CefClient {
        +GetRequestHandler()
    }

    class CefRequestHandler {
        +GetResourceRequestHandler()
        +OnBeforeBrowse()
    }

    class CefResourceRequestHandler {
        +OnBeforeResourceLoad()
    }

    class SDKManager {
        -sb_sdk_t* sdk
        +initialize()
        +shutdown()
        +checkRequest()
    }

    CefClient --> CefRequestHandler
    CefRequestHandler --> CefResourceRequestHandler
    CefResourceRequestHandler --> SDKManager
```

**Luồng gọi từ CEF đến AdBlock Engine**

```mermaid
sequenceDiagram
    participant CEF
    participant Handler as CefResourceRequestHandler
    participant Manager as SDKManager
    participant API as AdBlock C API
    participant Engine as AdBlockEngine

    CEF->>Handler: OnBeforeResourceLoad(request)
    Handler->>Handler: Extract URL and context
    Handler->>Manager: checkRequest(context)
    Manager->>API: sb_adblock_check_request()
    API->>Engine: checkRequest()
    Engine-->>API: Decision
    API-->>Manager: ALLOW / BLOCK
    Manager-->>Handler: Decision

    alt BLOCK
        Handler-->>CEF: RV_CANCEL
    else ALLOW
        Handler-->>CEF: RV_CONTINUE
    end
```

**Các tình huống cần xử lý**

| Vấn đề | Giải pháp |
|---|---|
| CEF callback chạy trên IO thread | SDK API phải thread-safe |
| Nhiều request đồng thời | Dùng immutable rule snapshot hoặc read-write synchronization |
| SDK bị destroy khi callback đang chạy | Quản lý lifecycle và shutdown theo thứ tự |
| Rule reload trong lúc request | Parse rules trước, sau đó publish snapshot mới |
| Qt UI cập nhật statistics | Dùng queued signal hoặc event dispatch |
| URL không hợp lệ | Quy định policy rõ ràng, tránh crash |

## 7. Mở rộng và bảo trì

### 7.1. Điểm tích hợp cho tính năng mới

| Tính năng | Điểm tích hợp đề xuất | Ngữ cảnh hoặc chính sách cần bổ sung |
|---|---|---|
| Tracker Protection | Luồng network request | Nguồn khởi tạo, URL đích, danh sách tracker và chính sách first-party/third-party. |
| Script Blocker | Luồng request tài nguyên script | Loại tài nguyên, URL và phạm vi rule theo trang. Script inline cần điểm tích hợp ở tầng trang nếu được đưa vào phạm vi. |
| Cookie Control | Luồng xử lý cookie của trình duyệt | Ngữ cảnh first-party/third-party, thao tác lưu hoặc gửi và chính sách theo site. |
| Popup Blocker | Luồng yêu cầu mở cửa sổ hoặc tab mới | URL nguồn, URL đích, thao tác người dùng và chính sách mở cửa sổ. |

Khi thêm module, định nghĩa dữ liệu vào và quyết định của sự kiện trước, sau đó triển khai policy trong SDK, bổ sung hàm C API và nối adapter tương ứng. Duy trì chữ ký và layout của kiểu public đã phát hành. Khi cần thêm dữ liệu, ưu tiên kiểu hoặc hàm mới có version rõ ràng. Kiểm thử policy riêng trong SDK và thêm bài tích hợp cho sự kiện trình duyệt.

### 7.2. Build và kiểm thử SDK

- Duy trì public headers, phiên bản SDK, quy tắc tương thích ABI và gói CMake install/export. Tách mã đặc thù nền tảng khi cần. Đích build SDK gồm `.a` và `.so` trên Linux, `.lib` và `.dll` trên Windows và `.a` và `.dylib` trên macOS.
- Kiểm thử riêng từng engine, kiểm thử tích hợp qua C API và thêm bài đo hiệu năng cho luồng request. GoogleTest trong tài liệu gốc là công cụ đề xuất cho phần unit test mở rộng. Bản demo hiện chạy test C/C++ qua CTest.
- Tài liệu thiết kế đề xuất ASan để kiểm tra lỗi bộ nhớ, TSan để kiểm tra race condition, `clang-tidy` để phân tích tĩnh và Git để quản lý mã nguồn.

## 8. Mã nguồn và hướng dẫn chạy bản demo tích hợp Qt/CEF

Bản demo tích hợp ở commit `982f72c` nhắm Linux x86_64 với X11 hoặc XWayland, dùng CEF 158 và đã được build bằng GCC 14.2. Matcher của demo hỗ trợ lọc request theo domain và ngoại lệ theo domain hoặc URL chính xác. Lọc phần tử HTML/CSS, lọc script theo đường dẫn và hỗ trợ đầy đủ EasyList/Adblock Plus nằm ngoài phạm vi bản demo. [Giai đoạn xây dựng lại giao diện](../docs/designUI.md)

### 8.1. Cấu trúc mã nguồn bản demo

Hai thành phần nằm trong hai thư mục riêng của gói demo và có thể build độc lập. Khi build ứng dụng riêng, CMake tìm SDK đã cài qua `find_package(SecureBrowser)`.

```text
secure-browser-demo/
├── secure-browser-sdk/
│   ├── include/secure_browser/
│   │   ├── secure_browser.h
│   │   └── adblock.h
│   ├── src/adblock.cpp
│   ├── cmake/
│   └── tests/
├── secure-browser-app/
│   ├── CMakeLists.txt
│   ├── cmake/cef.cmake
│   ├── ui/
│   │   ├── CMakeLists.txt
│   │   ├── main.cpp
│   │   ├── mainwindow.h/.cpp
│   │   └── mainwindow.ui
│   └── cef/
│       ├── browser/browser_session.h/.cpp
│       ├── runtime/cef_runtime.h/.cpp
│       ├── client/browser_client.h/.cpp
│       ├── integration/cef_request_adapter.h/.cpp
│       └── sdk/
│           ├── session.h/.cpp
│           └── adblock/
│               ├── adblock.h/.cpp
│               └── adblock.rules
├── scripts/fetch-cef-linux64.sh
└── docs/design.md
```

```mermaid
flowchart TB
    UI["Qt 6 UI"] -->|"Điều hướng"| CEF["Chromium qua CEF"]
    CEF -->|"Request callback"| Bridge["CEF Bridge"]
    Bridge -->|"Kiểm tra request"| AppSdk["App · cef/sdk"]
    UI -->|"Nạp rule, bật/tắt, đọc thống kê"| AppSdk
    AppSdk --> API["Public C API"]
    API --> Match["So khớp URL"]
    Match --> Rules["Bộ rule bất biến"]
    Match --> Stats["Bộ đếm atomic"]
    API -->|"Đọc thống kê"| Stats
```

Trong bản thiết kế mở rộng, SDK có thể tách thêm lớp quản lý module, các engine bảo mật và phần hạ tầng dùng chung. Bản demo hiện gom phần xử lý AdBlock trong `src/adblock.cpp`. CEF Bridge thuộc ứng dụng và gọi SDK qua C API.

### 8.2. Luồng AdBlock trong bản demo

```mermaid
sequenceDiagram
    participant C as CEF
    participant B as CEF Bridge
    participant S as AdBlock SDK
    C->>B: OnBeforeResourceLoad
    B->>S: sb_adblock_check_request
    alt URL khớp rule chặn
        S-->>B: BLOCK, tăng bộ đếm chặn
        B-->>C: RV_CANCEL
    else Cho phép hoặc SDK trả lỗi
        S-->>B: ALLOW hoặc mã lỗi
        B-->>C: RV_CONTINUE
    end
```

CEF trích URL đích, nguồn khởi tạo request và loại tài nguyên. Matcher của demo quyết định dựa trên URL đích. Khi AdBlock bật, thứ tự xét rule là **ngoại lệ URL**, **ngoại lệ domain**, **domain chặn**, rồi **cho phép mặc định**. Domain khớp chính xác hoặc theo ranh giới subdomain. Địa chỉ IPv4 khớp chính xác. Khi AdBlock tắt, SDK cho phép request và bộ đếm chặn giữ nguyên.

| API | Vai trò |
|---|---|
| `sb_sdk_create`, `sb_sdk_destroy` | Tạo và giải phóng handle SDK. |
| `sb_adblock_load_rules` | Đọc, kiểm tra và thay bộ rule. Báo số dòng nếu có lỗi cú pháp. |
| `sb_adblock_check_request` | Trả quyết định `ALLOW` hoặc `BLOCK` qua tham số đầu ra. |
| `sb_adblock_set_enabled` | Bật hoặc tắt AdBlock. |
| `sb_adblock_get_stats` | Đọc bộ đếm `blocked` và `allowed` của handle SDK. |

Callback request chạy trên luồng IO của CEF. Qt đọc bộ đếm khoảng mỗi 200 ms trên luồng giao diện. Khi đóng ứng dụng, trình duyệt đóng trước, sau đó gọi `CefShutdown()` rồi mới giải phóng SDK để callback còn lại vẫn có handle hợp lệ.
