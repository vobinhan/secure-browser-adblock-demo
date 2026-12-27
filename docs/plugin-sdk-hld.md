# HLD — Secure Browser SDK Core và plugin

**Mục tiêu phát hành.** Client tích hợp bản Core hỗ trợ plugin một lần. Với tính năng dùng được các hook và dữ liệu đã công bố, đội SDK phát hành riêng module `.so`. Client cài module, cấu hình bật tính năng và khởi động lại. Executable của client, Core và CEF giữ nguyên trong lần cập nhật này.

Thiết kế dựa trên SDK 2.4 tại revision `58dd1a398b8e78a019c4ccca75d40975ceeb705a`. Hiện tại, CMake ghép AdBlock vào SDK và `SecurityManagerAdapter` sở hữu rule loader. Bước chuyển sang Core hỗ trợ plugin phải hoàn thành trước khi phân phối module riêng. Phạm vi đầu tiên là browser SDK động trên Linux x86_64. [Kiến trúc hiện tại](qt-sdk-adblock-flow.md) · [SDK CMake](../secure-browser-sdk/CMakeLists.txt#L58) · [Kế hoạch triển khai](plugin-sdk-design-plan.md)

## 1. Kiến trúc thành phần

```mermaid
flowchart LR
    App["Qt app / browser của khách hàng"]
    subgraph Core["Core SDK · libsecure_browser.so.2"]
        VC["Public C API"]
        Runtime["CefRuntime + BrowserManager"]
        Adapter["CEF Adapters"]
        Policy["SecurityManagerAdapter"]
        PM["PluginManager"]
        VC --> Runtime
        VC --> PM
        Runtime --> Adapter
        Adapter --> Policy
        PM -->|"Công bố danh sách hook"| Policy
    end
    CEF["Chromium / CEF runtime"]
    subgraph Modules["Các module build riêng"]
        Ads["libplugin_adblock.so"]
        Cookie["libplugin_cookie.so"]
        Popup["libplugin_popup.so"]
    end
    App -->|Link với Core| VC
    Runtime -->|Tạo và quản lý browser| CEF
    CEF -->|Callback request, cookie, popup| Adapter
    PM -->|Khám phá, khởi tạo và cấu hình qua C ABI| Modules
    Policy -->|Gọi hook qua C ABI| Modules
    Config["plugins/features.json"] --> PM
```

| Thành phần | Trách nhiệm |
| --- | --- |
| Core browser | Giữ C API và opaque handle, sở hữu CEF runtime, điều hướng, cửa sổ, browser chính và vòng đời popup. |
| CEF adapters | Chuyển callback CEF thành dữ liệu sự kiện C và áp dụng quyết định cuối cùng trở lại CEF. |
| `PluginManager` | Khám phá và xác thực ABI lúc khởi động, tạo instance theo SDK, áp dụng cấu hình và công bố tập hook đang bật. |
| `SecurityManagerAdapter` | Xét chuỗi policy theo sự kiện, tổng hợp quyết định và ghi thống kê tương thích cho AdBlock. |
| Plugin | Chứa logic policy, cấu hình và rule riêng. Build chỉ với header Plugin C ABI và dependency của module. |
| App | Dùng C API sẵn có cho AdBlock. App cần hiển thị tính năng phát hành sau có thể dùng API liệt kê và cấu hình chung ngay từ lần tích hợp đầu. |

Bản Core đầu tiên giữ nhóm hàm AdBlock hiện tại và bổ sung API chung theo ID tính năng. Cookie và Popup không yêu cầu hàm C chuyên biệt. Hai ranh giới nhị phân được quản lý riêng. App dùng Browser C ABI hiện hành, còn module dùng **Plugin C ABI v1** và khai báo capability mà nó cần. [Header AdBlock hiện tại](../secure-browser-sdk/include/secure_browser/adblock.h) · [LLD/OOD và hợp đồng ABI](plugin-sdk-lld.md)

## 2. Gói phát hành và cấu hình phía client

```text
<sdk-prefix>/
├── bin/                        # CEF runtime, tài nguyên và subprocess
├── include/secure_browser/     # C API của ứng dụng
├── lib/                        # Browser SDK và CMake package
└── plugins/
    ├── libplugin_adblock.so     # Đi cùng bản Core đầu tiên
    ├── features.json            # Cấu hình do khách hàng quản lý
    ├── libplugin_cookie.so      # Thêm trong đợt phát hành riêng
    └── libplugin_popup.so       # Thêm trong đợt phát hành riêng
```

1. Ở đợt đầu, client cài Core và CEF, tích hợp C API theo nhu cầu và xác nhận AdBlock đi kèm hoạt động. Core đọc `plugins/` của prefix được cài khi `sb_sdk_create()` chạy.
2. Khi phát hành tính năng mới, đội SDK xác nhận module tương thích với ABI, capability, kiến trúc và runtime đã công bố, rồi phân phối đúng file `.so` và metadata phát hành để xác thực ở bước cài đặt. Rule mặc định đi ngay trong module. Để cài bằng một payload, module chỉ dùng dependency đã có trên nền tảng hỗ trợ hoặc dependency đã được đóng vào module.
3. Khi app dừng, client đặt `.so` đã xác thực vào `plugins/`, cấu hình bật ID tương ứng trong `features.json` và mở lại app. Thứ tự cấu hình là mặc định của module → cấu hình tại máy khách → lời gọi C API trong phiên chạy.
4. Khi rollback, client dừng app, tắt ID trong cấu hình hoặc thay module về bản tương thích trước đó, rồi khởi động lại.

**Quy tắc kích hoạt.** Cài module làm tính năng xuất hiện ở lần khởi động tiếp theo. Tính năng bắt đầu ở trạng thái tắt nếu chưa được cấu hình bật. Core áp dụng cấu hình ở startup để executable đã phát hành có thể dùng tính năng mà không cần UI mới. API chung chỉ cần cho các app muốn hiển thị hoặc điều khiển tính năng trong phiên. Cài module mới không phụ thuộc vào việc thay đổi hồ sơ hoặc xoá dữ liệu browser.

**Phạm vi bản động và bản tĩnh.** Quy trình trên nghiệm thu với Core động. CMake vẫn giữ đường build browser tĩnh hiện có. Tích hợp plugin cho host link tĩnh cần xác định prefix trong lần build/tích hợp đầu vì executable đã chứa Core. Bản core-only vẫn phục vụ API tạo instance và đọc phiên bản. [Đường build và install hiện tại](build-commands.md)

## 3. Capability phải có trước khi phát hành Core

| Capability v1 | Điểm tích hợp CEF | Giá trị khi chưa có policy | Phạm vi hợp đồng ban đầu |
| --- | --- | --- | --- |
| `REQUEST` | `OnBeforeResourceLoad()` | Theo xử lý mặc định của CEF | Nhận URL, loại tài nguyên và ngữ cảnh site. Chặn hoặc cho qua. |
| `COOKIE_SEND` và `COOKIE_SAVE` | `GetCookieAccessFilter()`, `CanSendCookie()`, `CanSaveCookie()` | Theo xử lý cookie mặc định của CEF | Chính sách với cookie mạng. `document.cookie` cần đánh giá riêng nếu được yêu cầu. |
| `POPUP` | `OnBeforePopup()`, các callback tạo, hủy và đóng cửa sổ | Từ chối popup như browser 2.4 | Plugin có thể chặn hoặc đề nghị mở popup. Core sở hữu cửa sổ, kiểm tra chế độ hỗ trợ và quản lý vòng đời. |

Core v1 phải chứng minh cả nhánh cho phép popup và nhánh đóng hết popup trước khi shutdown trên chế độ Qt nhúng X11. Đề xuất dùng một cửa sổ native riêng do Core quản lý khi policy cho phép. Chế độ chưa có đường tạo và đóng cửa sổ đã kiểm thử tiếp tục dùng mặc định chặn. [Callback popup hiện tại](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L62) · [Browser Manager](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L61)

## 4. Luồng triển khai tính năng mới

```mermaid
sequenceDiagram
    actor Ops as Client triển khai
    participant FS as SDK prefix
    participant App as App đã tích hợp
    participant Core as Core đã phát hành
    participant CEF as CEF
    participant Plugin as Module mới

    Ops->>FS: Cài module .so đã xác thực khi app dừng
    Ops->>FS: Cấu hình ID và enabled trong features.json
    Ops->>App: Khởi động lại executable hiện có
    App->>Core: sb_sdk_create()
    Core->>FS: Đọc plugin và cấu hình
    Core->>Plugin: Thương lượng ABI, tạo instance và áp dụng cấu hình
    App->>Core: Khởi tạo CEF và tạo browser
    CEF->>Core: Phát sự kiện đã được Core hỗ trợ
    Core->>Plugin: Gọi hook đã đăng ký
    Plugin-->>Core: Quyết định của policy
    Core-->>CEF: Áp dụng quyết định
```

**Bảo mật và hiệu năng.** Plugin native chạy trong tiến trình browser với quyền của tiến trình. Bên triển khai xác thực module trước khi cài và giới hạn quyền ghi vào thư mục plugin. Core chỉ quét thư mục cài đặt đã xác định. Hook trả quyết định đồng bộ trong callback CEF và đọc cấu hình đã chuẩn bị trong bộ nhớ. Cấu hình lỗi giữ cấu hình đang có khi cập nhật runtime. Plugin sai ABI hoặc thiếu capability được báo riêng, các module hợp lệ khác tiếp tục được nạp.

## 5. Điều kiện phát hành

| Kiểm tra | Tiêu chí đạt |
| --- | --- |
| Chuyển Core một lần | App đã build với Browser C API cũ chạy trên Core hỗ trợ plugin và dùng được AdBlock. Cấu trúc public, symbol và SONAME được kiểm tra trước khi phát hành. |
| Kiểm chứng khả năng trước khi chốt Core | Plugin thử thực sự nhận được hook cookie gửi/lưu và popup. Thử nhánh cho phép và chặn, thử đóng browser khi popup còn mở hoặc đang tạo. |
| Cập nhật chỉ bằng plugin | Chụp checksum Core, CEF và executable app. Cài Cookie hoặc Popup, cấu hình bật, khởi động lại và xác minh tính năng. Ba checksum vẫn khớp. |
| Tương thích và khôi phục | Module sai ABI, thiếu capability hoặc trùng ID bị từ chối. Tắt hoặc gỡ module rồi khởi động lại khôi phục hành vi đã định nghĩa cho hook. |

Phạm vi plugin-only được xác định theo **khả năng thực sự có sẵn trong Core**. Nếu một tính năng cần callback mới, dữ liệu mới hoặc cách điều khiển CEF mới ngoài ABI v1, phần tích hợp đó thuộc một bản Core mới. [Thiết kế lớp, ABI và callback](plugin-sdk-lld.md)
