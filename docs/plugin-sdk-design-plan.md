# Kế hoạch thiết kế SDK browser mở rộng bằng plugin .so

Thiết kế chi tiết được tách thành [HLD kiến trúc Core và plugin](plugin-sdk-hld.md) và [LLD/OOD mô hình lớp, ABI và sequence](plugin-sdk-lld.md).

**Mục tiêu:** phát hành Core SDK cùng AdBlock một lần. Khi bổ sung Cookie Control hoặc Popup Blocker, khách hàng cài plugin `.so` tương ứng vào `plugins/` và khởi động lại ứng dụng. Core SDK, bộ CEF đi kèm và executable của ứng dụng giữ nguyên với các plugin tương thích.

SDK 2.4 hiện ghép trực tiếp object của AdBlock vào thư viện browser. Nó chưa có bộ nạp plugin, hook lọc cookie hay cơ chế quản lý popup được phép mở. Vì vậy, khách hàng dùng SDK 2.4 cần cài **một bản Core hỗ trợ plugin** trước khi áp dụng quy trình chỉ gửi `.so`. Phạm vi phát hành đầu tiên đề xuất là Linux x86_64, cùng mức tương thích hệ thống mà Core công bố. [CMake SDK hiện tại](../secure-browser-sdk/CMakeLists.txt#L58) · [SDK instance](../secure-browser-sdk/src/sdk_core/sdk_instance.h) · [Xử lý popup hiện tại](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L62)

## 1. Kiến trúc và bố cục gói phát hành

```mermaid
flowchart LR
    App["Qt app hoặc browser của khách hàng"] --> API["Public C API"]
    subgraph Core["Core SDK · libsecure_browser.so.2"]
        API
        Browser["CefRuntime và BrowserManager"]
        Adapter["CEF adapters"]
        Dispatch["SecurityManagerAdapter"]
        Manager["PluginManager"]
        ABI["Plugin C ABI v1"]
        API --> Browser
        API --> Manager
        Browser --> Adapter
        Adapter --> Dispatch
        Dispatch --> ABI
        Manager --> ABI
    end
    CEF["CEF đi kèm"] -->|sự kiện có sẵn trong Core| Adapter
    ABI --> AdBlock["libplugin_adblock.so · phát hành đầu"]
    ABI -.-> Cookie["libplugin_cookie.so · bổ sung sau"]
    ABI -.-> Popup["libplugin_popup.so · bổ sung sau"]
```

| Thành phần | Trách nhiệm |
| --- | --- |
| Core SDK | Giữ Public C API, vòng đời CEF, browser và cửa sổ, quản lý plugin theo SDK instance, chuyển sự kiện và áp dụng quyết định vào CEF. Dùng tên thư viện hiện tại `libsecure_browser.so.2` nếu kiểm thử xác nhận ABI browser cũ được giữ. |
| PluginManager | Tìm plugin từ thư mục cài đặt, kiểm tra tương thích, quản lý handle thư viện, tạo instance policy, bật/tắt và cung cấp trạng thái cho host. |
| Plugin | Chứa rule, cấu hình mặc định và logic quyết định của một tính năng. Biên dịch thành target CMake `MODULE` riêng từ header Plugin ABI. Plugin nhận dữ liệu C và trả quyết định. |
| App | Link với Core qua target SDK hiện có. Dùng API AdBlock hoặc API chung để phát hiện, chọn và cấu hình tính năng đã cài. |

```text
secure-browser-sdk-browser-linux-x86_64/
├── bin/                          # CEF và secure_browser_subprocess
├── include/secure_browser/       # Header C cho ứng dụng
├── lib/                          # libsecure_browser.so.2 và metadata CMake
└── plugins/
    ├── libplugin_adblock.so      # Có trong gói phát hành đầu tiên
    ├── libplugin_cookie.so       # Thêm sau
    └── libplugin_popup.so        # Thêm sau
```

Plugin build chỉ cần hợp đồng Plugin C ABI, toolchain và dependency nội bộ của plugin. Gói plugin có một payload `.so` cho mỗi tính năng. Dữ liệu mặc định đi cùng module. Quy trình thay plugin trong tài liệu áp dụng cho gói Core động. Executable đã link tĩnh SDK 2.4 cần build lại một lần để chuyển sang Core có bộ nạp plugin.

Khi triển khai, đặt loader tại `secure-browser-sdk/src/plugin_manager/`, hợp đồng ABI tại `secure-browser-sdk/include/secure_browser_plugin/` và target của các policy dưới `secure-browser-sdk/plugins/`. `SecurityManagerAdapter` sẽ điều phối qua bảng hook thay cho sở hữu trực tiếp loader AdBlock. `CefAdapter` và `ResourceRequestHandler` tiếp tục chuyển đổi dữ liệu CEF ở biên của Core. [SecurityManagerAdapter hiện tại](../secure-browser-sdk/src/security_manager/security_manager_adapter.h) · [CEF resource callback](../secure-browser-sdk/src/cef_adapter/resource_request_handler.cpp)

## 2. Public C API của app và ABI dành cho plugin

Trong bản phát hành đầu, **AdBlock là tính năng duy nhất có nhóm hàm C riêng**. Giữ các hàm `sb_sdk_adblock_*` và layout thống kê hiện có. Core chuyển thao tác nạp rule, bật/tắt và thống kê đến plugin ID `adblock`. Các public handle `sb_sdk_t` và `sb_browser_t` vẫn là opaque. [C API AdBlock hiện tại](../secure-browser-sdk/include/secure_browser/adblock.h) · [SDK core API](../secure-browser-sdk/include/secure_browser/secure_browser.h)

Để executable cũ có thể dùng plugin mới, bản Core đầu tiên cần công bố API quản lý tính năng dùng chung. Các tên dưới đây minh họa hợp đồng cần chốt trong giai đoạn thiết kế ABI.

| API chung đề xuất | Ứng dụng sử dụng |
| --- | --- |
| `sb_sdk_get_feature_count()` và `sb_sdk_get_feature_info()` | Liệt kê ID ổn định, phiên bản, trạng thái và khả năng cấu hình theo từng module đang cài. |
| `sb_sdk_feature_set_enabled(sdk, feature_id, enabled)` | Bật/tắt một module bằng ID. Cùng một UI danh sách có thể hiển thị module ra đời sau. |
| `sb_sdk_feature_configure(sdk, feature_id, data, size)` | Chuyển cấu hình có phiên bản, chẳng hạn JSON UTF-8. Module kiểm tra dữ liệu trước khi công bố cấu hình mới. |
| `sb_sdk_feature_get_stats(sdk, feature_id, ...)` | Lấy thống kê đã chuẩn hóa hoặc payload có phiên bản. Consumer giữ bộ đệm và có thể hỏi kích thước trước khi đọc. |

App đã tích hợp API chung có thể trình bày tính năng mới qua một màn hình cấu hình chung. Nếu khách hàng chỉ cần module tự chạy, Core đọc cấu hình kích hoạt mà khách hàng đã chọn lúc triển khai. Có thể hỗ trợ chế độ **tự bật các plugin đã được khách hàng phê duyệt** theo giá trị mặc định của bản phát hành. Nếu khách hàng chọn bật thủ công, chép `.so` và khởi động lại làm tính năng xuất hiện trong danh sách, rồi người dùng bật qua API chung. Một app chỉ dùng các nút cố định của AdBlock cần thay đổi UI nếu muốn có nút Cookie hoặc Popup riêng.

### Hợp đồng nhị phân giữa Core và plugin

- Plugin export một symbol C ổn định, ví dụ `sb_plugin_query_v1`. Qua đó Core nhận descriptor chứa `struct_size`, ABI major/minor, plugin ID, version, capability cần có và bảng con trỏ hàm. Core kiểm tra bảng trước khi gọi `create` hoặc các hook.
- Các bảng C của Core và plugin dùng kiểu số có kích thước cố định, opaque handle, con trỏ hàm C và cặp con trỏ–độ dài cho chuỗi/buffer. Chỉ thêm field vào cuối struct trong cùng major. Đọc đến kích thước đã công bố, kiểm tra giá trị và dùng bố cục tương thích trên nền tảng đã hỗ trợ.
- Plugin tự quản lý instance qua cặp `create`/`destroy`. Bên cấp phát chịu trách nhiệm giải phóng. Dữ liệu sự kiện Core cho mượn chỉ hợp lệ trong callback. Chuỗi mô tả do plugin cung cấp được Core sao chép khi đăng ký. Exception C++ được xử lý trong module phát sinh.
- Giữ dependency Qt, kiểu CEF và kiểu STL trong phần triển khai tương ứng. Plugin không link tới symbol nội bộ của Core. Khi cần thêm dịch vụ host, mở rộng bảng hàm C có phiên bản và capability.
- Core hỗ trợ plugin mới khi ABI major khớp, struct đủ phần bắt buộc, platform tương thích và Core cung cấp đủ capability yêu cầu. Plugin dùng hook hoặc dữ liệu Core cũ chưa có sẽ cần bản Core khác.

## 3. Các hook CEF cần có trong Core từ lần phát hành đầu

Core giữ các callback CEF và cung cấp dữ liệu sự kiện tối thiểu cho plugin. Bản đầu triển khai đầy đủ đường dispatch dưới đây. AdBlock đăng ký hook request ngay, còn cookie và popup có thể được kiểm chứng bằng plugin thử trước khi phát hành.

| Sự kiện và thread | CEF gọi vào Core | Dữ liệu và quyết định Plugin ABI | Hành vi Core khi chưa có plugin |
| --- | --- | --- | --- |
| Request tài nguyên trên CEF I/O | `GetResourceRequestHandler()` rồi `OnBeforeResourceLoad()` | URL, loại tài nguyên, ngữ cảnh first-party hoặc third-party và định danh browser. `BLOCK` dẫn đến `RV_CANCEL`, còn `PASS` cho request tiếp tục. | Cho request qua khi không có policy chặn. |
| Cookie mạng trên CEF I/O | `GetCookieAccessFilter()` trả filter của Core. Filter nhận `CanSendCookie()` và `CanSaveCookie()`. | Chiều gửi/lưu, URL, ngữ cảnh site, domain, path và cờ cookie cần thiết. Tránh trao giá trị cookie nếu policy chỉ cần metadata. `BLOCK` trả `false` cho CEF ở bước tương ứng. | Giữ hành vi cookie mặc định của CEF. Phiên bản đầu giới hạn ở cookie đi qua hook mạng. Truy cập `document.cookie` cần đánh giá riêng ở Core. |
| Popup trên CEF UI | `CefLifeSpanHandler::OnBeforePopup()` | URL opener, URL đích, cờ user gesture, disposition và ID định danh. Plugin trả `PASS`, `BLOCK` hoặc yêu cầu `ALLOW` trong phạm vi Core quản lý được. | Giữ mặc định chặn popup như hiện tại. |

Nếu muốn cho popup hợp lệ mở, Core cần có sẵn mô hình vòng đời popup trong bản phát hành đầu. Core dùng client riêng hoặc lưu các browser theo ID và theo dõi popup đã mở. Nó cấp quyền tạo cửa sổ qua CEF và đóng tất cả popup trước khi shutdown. Trường hợp thiếu đường hiển thị hợp lệ, Core tiếp tục chặn. Cấu trúc hiện tại chỉ lưu một `m_browser` trên adapter, nên cần hoàn thành phần này trước khi hứa plugin Popup có thể cho phép mở cửa sổ mà chỉ thay `.so`. [Adapter hiện tại](../secure-browser-sdk/src/cef_adapter/cef_adapter.h#L61) · [Browser Manager hiện tại](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L72)

Các hook quyết định đồng bộ trong lần callback. Plugin đọc cấu hình đã chuẩn bị trong bộ nhớ và trả kết quả nhanh. Core gọi các plugin cùng hook theo thứ tự cố định. Quyết định chặn đầu tiên kết thúc đánh giá request hoặc cookie. Ngoại lệ của AdBlock chỉ áp dụng cho AdBlock. Với popup, một quyết định `BLOCK` có quyền phủ quyết và `ALLOW` chỉ có hiệu lực nếu Core có thể quản lý cửa sổ đó. [Luồng request và thống kê hiện tại](qt-sdk-adblock-flow.md)

## 4. Nạp plugin, kích hoạt và shutdown

```mermaid
sequenceDiagram
    actor Operator as Người triển khai
    participant App as Executable của khách hàng
    participant Core as Core SDK và PluginManager
    participant Module as Plugin .so
    participant CEF as CEF

    Operator->>Operator: Cài file .so đã xác thực vào plugins/
    Operator->>App: Khởi động lại app hiện có
    App->>Core: sb_sdk_create()
    Core->>Core: Tìm thư mục plugins/ từ prefix của SDK
    Core->>Module: dlopen(path, RTLD_NOW và RTLD_LOCAL)
    Core->>Module: dlsym() rồi gọi sb_plugin_query_v1()
    Module-->>Core: Descriptor, khả năng và bảng hàm
    Core->>Core: Kiểm tra ABI, platform và ID trùng
    Core->>Module: create() cho SDK instance
    App->>Core: Dùng API AdBlock hoặc API quản lý tính năng
    App->>Core: sb_runtime_initialize_x11() và tạo browser
    CEF->>Core: Callback request, cookie hoặc popup đã hỗ trợ
    Core->>Module: Gọi hook của plugin đang bật
    Module-->>Core: Quyết định
    Core-->>CEF: Áp dụng quyết định qua CEF callback
    App->>Core: Đóng browser, chờ callback và shutdown CEF
    App->>Core: sb_sdk_destroy()
    Core->>Module: destroy() khi instance không còn được dùng
    Core->>Core: dlclose() sau khi không còn instance hay callback tham chiếu
```

- Nạp plugin ngay trong quá trình tạo SDK instance để giữ luồng app hiện tại có thể gọi API AdBlock trước khi CEF khởi động. Đọc thư mục `plugins/` cố định theo vị trí gói đã cài. Ghi rõ plugin nào nạp thành công, bị từ chối do phiên bản, dependency hoặc ID trùng. Nếu plugin AdBlock không khả dụng, API cấu hình trả trạng thái phù hợp và app có thể báo tính năng không khả dụng.
- Chỉ nạp module do nhà phát hành hoặc khách hàng phê duyệt. Quy trình cài đặt xác thực nguồn và chữ ký hoặc checksum có nguồn tin cậy trước khi đưa `.so` vào thư mục do bên triển khai quản lý. Thư mục dùng để nạp module cần tách khỏi thư mục tải xuống và dữ liệu web. `RTLD_LOCAL` giới hạn phạm vi symbol khi liên kết. Plugin native vẫn chạy với quyền của tiến trình browser. [Linux dlopen](https://man7.org/linux/man-pages/man3/dlopen.3.html) · [Linux dlsym](https://man7.org/linux/man-pages/man3/dlsym.3.html)
- Tắt plugin bằng cách ngừng phân phối callback mới cho instance đó. Callback đã bắt đầu giữ quyền sở hữu tới khi trả về. Bản đầu áp dụng cài mới, nâng cấp và rollback khi app đã dừng hoặc ở lần khởi động sau. Việc thay file dùng thao tác đổi tên nguyên tử sau khi file mới đã sẵn sàng.
- Với thay đổi cấu hình runtime, module chuẩn bị snapshot bất biến rồi thay trong một bước, giống loader AdBlock hiện tại. Core giữ handle thư viện cho đến khi callback và plugin instance kết thúc. Không gọi ngược vào thao tác browser từ worker hoặc trong hook ra quyết định. [Snapshot AdBlock hiện tại](../secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp#L51) · [Vòng đời CEF hiện tại](../secure-browser-sdk/include/secure_browser/browser.h#L106)

## 5. Kế hoạch triển khai và điều kiện nghiệm thu

| Giai đoạn | Hạng mục | Kết quả cần kiểm tra |
| --- | --- | --- |
| 1. Chốt ABI và baseline | Ghi lại symbol, header, SONAME và hành vi SDK 2.4. Định nghĩa descriptor v1, API quản lý tính năng, trạng thái nạp lỗi và dữ liệu cho request, cookie, popup. | App C cũ build và link qua header hiện có. Plugin ABI v1 có test kiểm tra layout, kích thước và negotiation. |
| 2. Tạo PluginManager | Nạp module Linux, kiểm tra descriptor, phân bổ instance, quản lý trạng thái và thời điểm unload. Viết plugin thử đơn giản. | Nạp được module hợp lệ. Báo lỗi riêng cho file thiếu, sai kiến trúc, thiếu symbol hoặc dependency, ABI lệch, capability thiếu, ID trùng. Kiểm tra nhiều SDK instance và shutdown. |
| 3. Tách AdBlock | Chuyển parser, snapshot, matcher và cấu hình AdBlock sang `libplugin_adblock.so`. Các hàm `sb_sdk_adblock_*` chuyển tiếp tới module này. | Các test bật/tắt, precedence, nạp file lỗi, snapshot và bộ đếm của SDK 2.4 tiếp tục đạt. Build Qt bằng gói đã cài và chạy demo chặn request qua CEF. |
| 4. Hoàn tất hook mở rộng | Tích hợp `CefCookieAccessFilter` và dispatch popup. Tách vòng đời popup khỏi browser chính. Dùng hai plugin thử để gửi quyết định qua ABI v1. | Cookie thử chặn gửi hoặc lưu theo chính sách. Popup thử chặn và cho phép trong phạm vi Core. Đóng browser và popup đúng thứ tự và tránh callback use-after-free. |
| 5. Phát hành Core hỗ trợ plugin | Đóng gói Core, CEF, SDK headers, `libplugin_adblock.so` và hướng dẫn API chung. Lưu bộ binary phát hành để kiểm thử tương thích cho lần sau. | App đang dùng các hàm AdBlock cũ tiếp tục hoạt động sau khi thay SDK bằng bản tương thích. Gói mới có thể được cài sạch và kiểm tra độc lập với source tree. |
| 6. Phát hành Cookie và Popup | Build từng `.so` từ ABI v1. Chạy trên **bản Core và app đã đóng băng** ở giai đoạn 5. Cài từng module, khởi động lại, kiểm tra khám phá, kích hoạt rồi rollback. | Checksum của executable, Core và CEF giống trước khi cài. Plugin mới hoạt động qua hook có sẵn. Gỡ module rồi khởi động lại để trở về hành vi mặc định. |

Điều kiện phát hành quan trọng nhất là thử thành công giai đoạn 4 **trước khi** gửi Core giai đoạn 5. Kiểm thử plugin mới trên binary Core đã phát hành là bằng chứng khách hàng có thể bổ sung tính năng chỉ bằng một file `.so`. Nếu tính năng tương lai cần hook CEF, dữ liệu hoặc quyền điều khiển ngoài hợp đồng v1, phải phát hành Core hỗ trợ khả năng đó.
