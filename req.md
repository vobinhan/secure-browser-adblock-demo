Phat trien mot bo [SDK Secure su dung Chronium lam nen tang] cho [Browser]
Yeu cau:
- Khi Browser/App chay tren nhieu nen tang (linux, window, macos, android,...), hoac UI phat trien bang ngon ngu hoac cong nghe khac (qt, python, koltin,...) thi bo [SDK Secure dua tren nhan Chronium] van dap ung duoc
- Tích hợp vào các ứng dụng Browser khác nhau.
- Cung cấp các chức năng bảo mật thông qua API.
- Hỗ trợ nhúng cửa sổ con native, cửa sổ CEF riêng và OSR qua Public C API.
- Dễ dàng mở rộng thêm Security Features.
- Hỗ trợ Static Library và Shared Library.
- Có khả năng hoạt động trên nhiều nền tảng.

| Thành phần | Công nghệ | Vai trò |
|---|---|---|
| Programming Language | C++17 cho policy, C++20 cho bản tích hợp CEF | Ngôn ngữ phát triển SDK |
| Browser Engine | CEF | Nhúng Chromium vào ứng dụng |
| Browser Core | Chromium | Xử lý HTML, CSS, JavaScript, Network |
| UI Framework | Qt 6 | Xây dựng giao diện Browser |
| Build System | CMake | Build SDK và Browser |
| Compiler | GCC / Clang / MSVC | Biên dịch đa nền tảng |
| Testing | GoogleTest | Unit Test và Integration Test |
| Debugging | GDB / ASan | Debug và kiểm tra memory |


Cách hoạt động
1. Ứng dụng khởi tạo SDK.
2. SDK khởi tạo CEF/Chromium.
3. Ứng dụng yêu cầu SDK tạo Browser.
4. Demo Qt lấy XID từ `browserView->winId()` và gọi `sb_browser_create_child()`. SDK gọi `CefWindowInfo::SetAsChild()` để nhúng Chromium vào Qt.
5. Ứng dụng gọi API để điều khiển Browser.
6. SDK quản lý request interception và security logic.
7. CEF hiển thị trang và nhận input trong cửa sổ con. Qt điều khiển điều hướng, AdBlock và resize qua C API.

**Các chế độ hiển thị của SDK**

- Demo dùng `sb_runtime_initialize_x11()` và `sb_browser_create_child()`. Public C API nhận XID của vùng chứa. CEF vẽ trực tiếp trong cửa sổ con.
- Host dùng cửa sổ riêng gọi `sb_runtime_initialize_windowed()` và `sb_browser_create_window()`.
- Host dùng OSR gọi `sb_runtime_initialize()` và `sb_browser_create()`. SDK cho host mượn khung hình BGRA qua callback `on_frame`. Host gửi viewport và input qua Public C API.

Khi có request, CEF gọi `CefAdapter::GetResourceRequestHandler()` để lấy `AdBlockRequestHandler`, rồi gọi `OnBeforeResourceLoad()` của handler này. Handler chuyển request thành `sb_request_t` và gọi `SecurityManager::getAdBlock().checkRequest()` trong SDK. CEF thực thi quyết định trả về. Nút AdBlock và bộ đếm trên Qt dùng Public C API để điều khiển và đọc trạng thái của cùng engine. [Sơ đồ xử lý AdBlock](docs/adblock.md) · [Build và tích hợp SDK](secure-browser-sdk/README.md)


```mermaid
flowchart TB
    subgraph APP["Browser Application - Qt6"]
        A["MainWindow"]
        B["Address Bar"]
        C["Navigation Controller"]
        T["Nút AdBlock và bộ đếm"]
        V["browserView · QWidget native"]
    end

    subgraph SDK["Secure Browser SDK - C++"]
        E["Public C API · Lệnh điều khiển"]
        F["SDK Core"]
        R["CEF Runtime"]
        G["Browser Manager"]
        H["CefAdapter · Vòng đời và đăng ký request handler"]
        Q["AdBlockRequestHandler"]
        I["Security Manager"]
        J["AdBlockEngine"]
        K["Popup Blocker · Dự kiến"]
        L["Tracker Blocker · Dự kiến"]
    end

    subgraph ENGINE["CEF / Chromium"]
        M["CefBrowser"]
        N["Chromium Renderer"]
        O["Network Request"]
        W["Cửa sổ con Chromium"]
    end

    A --> B
    A --> C
    A --> T
    A --> V

    B --> E
    C --> E
    T -->|"sb_adblock_set_enabled · sb_adblock_get_stats"| E
    V -->|"XID và kích thước pixel"| E

    E --> F
    F --> R
    F --> G
    G --> H
    F --> I

    I -.->|"Sở hữu"| J
    I -.-> K
    I -.-> L

    G -->|"SetAsChild()"| W
    W --> M
    M --> N
    N -->|"Hiển thị trang"| W
    W -->|"Nằm trong"| V
    M --> O

    O -->|"GetResourceRequestHandler()"| H
    H -->|"Tạo cho request"| Q
    O -->|"OnBeforeResourceLoad(request)"| Q
    Q -->|"getAdBlock().checkRequest(sb_request_t)"| J
    J -->|"ALLOW hoặc BLOCK"| Q
    Q -->|"Cho tải, hủy hoặc trả HTML 403 nội bộ"| O
```
