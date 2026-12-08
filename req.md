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
| Giao diện host | Qt 6 hoặc toolkit của ứng dụng | Điều khiển SDK qua C API |
| Build System | CMake | Build SDK và Browser |
| Compiler | GCC / Clang / MSVC | Biên dịch đa nền tảng |
| Debugging | GDB / ASan | Debug và kiểm tra memory |


Cách hoạt động
1. Ứng dụng khởi tạo SDK.
2. SDK khởi tạo CEF/Chromium.
3. Ứng dụng yêu cầu SDK tạo Browser.
4. Khi nhúng cửa sổ con X11, host truyền XID qua `sb_browser_create_child()`. SDK tạo cửa sổ con bằng `CefWindowInfo::SetAsChild()`.
5. Ứng dụng gọi API để điều khiển Browser.
6. SDK quản lý request interception và security logic.
7. CEF hiển thị trang và nhận input trong cửa sổ con. Host gọi C API để điều hướng, bật/tắt AdBlock và đổi kích thước.

**Các chế độ hiển thị của SDK**

- Host nhúng cửa sổ con X11 dùng `sb_runtime_initialize_x11()` và `sb_browser_create_child()`. Public C API nhận XID của vùng chứa. CEF vẽ trực tiếp trong cửa sổ con.
- Host dùng cửa sổ riêng gọi `sb_runtime_initialize_windowed()` và `sb_browser_create_window()`.
- Host dùng OSR gọi `sb_runtime_initialize()` và `sb_browser_create()`. SDK cho host mượn khung hình BGRA qua callback `on_frame`. Host gửi viewport và input qua Public C API.

**Hiện trạng:** `CefAdapter::GetResourceRequestHandler()` tạo `AdBlockRequestHandler`. Khi CEF gọi `OnBeforeResourceLoad()`, handler lấy URL đích và gọi `SecurityManager::getAdBlock().checkRequest(url)`. Host dùng Public C API để bật/tắt AdBlock và đọc bộ đếm. [Luồng AdBlock hiện tại](docs/adblock.md) · [Build và tích hợp SDK](secure-browser-sdk/README.md)

## Kiến trúc mở rộng các tính năng bảo mật

Sơ đồ dưới đây là thiết kế mở rộng. `SecurityManager` sở hữu các module và chuyển sự kiện đến policy tương ứng. `ResourceRequestHandler` dùng chung cho các tính năng xử lý tài nguyên, với một instance và trạng thái riêng cho mỗi request.

```mermaid
flowchart TB
    subgraph APP["Ứng dụng tích hợp SDK"]
        A["Giao diện ứng dụng"]
        C["Điều hướng"]
        T["Cấu hình và thống kê bảo mật"]
        V["Cửa sổ cha X11"]
    end

    subgraph SDK["Secure Browser SDK - C++"]
        E["Public C API"]
        F["SDK Core"]
        R["CEF Runtime"]
        G["Browser Manager"]
        H["CefAdapter · Vòng đời và đăng ký request handler"]
        Q["ResourceRequestHandler · Một instance mỗi request"]
        subgraph SECURITY["Các module bảo mật"]
            I["SecurityManager"]
            J["AdBlockEngine"]
            L["Tracker Protection · Dự kiến"]
            S["Script Blocker · Dự kiến"]
            CC["Cookie Control · Dự kiến"]
            K["Popup Blocker · Dự kiến"]
        end
    end

    subgraph ENGINE["CEF / Chromium"]
        M["CefBrowser"]
        N["Chromium Renderer"]
        O["Network Request"]
        W["Cửa sổ con Chromium"]
    end

    A --> C
    A --> T
    A --> V

    C --> E
    T -->|"Nạp policy, bật/tắt, đọc bộ đếm"| E
    V -->|"XID và kích thước pixel"| E

    E --> F
    F --> R
    F --> G
    G --> H
    F --> I

    I -->|"Xét rule quảng cáo"| J
    I -->|"Xét tracker và ngữ cảnh site"| L
    I -->|"Xét script tải qua mạng"| S
    I -->|"Xét gửi hoặc lưu cookie"| CC
    I -->|"Xét nguồn mở và user gesture"| K

    G -->|"SetAsChild()"| W
    W --> M
    M --> N
    N -->|"Hiển thị trang"| W
    W -->|"Nằm trong"| V
    M --> O

    O -->|"GetResourceRequestHandler()"| H
    H -->|"Tạo cho request"| Q
    O -->|"OnBeforeResourceLoad(request)"| Q
    Q -->|"checkResourceRequest()"| I
    I -->|"Quyết định tải tài nguyên"| Q
    Q -->|"Cho tải, hủy hoặc trả HTML 403 nội bộ"| O

    O -->|"GetCookieAccessFilter()"| Q

    M -->|"OnBeforePopup()"| H
    H -->|"checkPopup()"| I
    I -->|"Quyết định tạo popup"| H
    H -->|"Cho tạo hoặc hủy popup"| M
    H -->|"Theo dõi vòng đời popup được phép"| G
```

- **Request tài nguyên.** `SecurityManager` xét các policy đang bật theo thứ tự đề xuất **AdBlock → Tracker Protection → Script Blocker**. Quyết định `BLOCK` đầu tiên kết thúc đánh giá. Ngoại lệ trong một module cho request đi tiếp đến policy kế tiếp. Mỗi request bị chặn được ghi một lần theo module ra quyết định.
- **Cookie.** `CefCookieAccessFilter` hỏi Cookie Control ở thời điểm gửi hoặc lưu từng cookie.
- **Popup.** `CefAdapter::OnBeforePopup()` hỏi `SecurityManager` trước khi CEF tạo popup. `BrowserManager` theo dõi vòng đời những popup được phép tạo.
