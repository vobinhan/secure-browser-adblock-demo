# LLD / OOD — Secure Browser SDK Core và plugin

Tài liệu đặc tả các lớp, quyền sở hữu, ABI và sequence của thiết kế plugin-ready. Tên lớp và hàm mới trong tài liệu là đề xuất triển khai. Các hàm browser và AdBlock đã phát hành giữ nguyên chữ ký. [HLD](plugin-sdk-hld.md) · [C API hiện có](../secure-browser-sdk/include/secure_browser/browser.h)

## 1. Mô hình lớp và trách nhiệm

```mermaid
classDiagram
    direction LR
    class SdkInstance {
        <<opaque sb_sdk_t>>
        +initializePlugins()
    }
    class PluginManager {
        +loadInstalledPlugins()
        +configure(featureId, payload)
        +setEnabled(featureId, enabled)
        +getFeatureInfo(index)
        +shutdown()
    }
    class PluginLoader {
        +discover(pluginRoot)
        +openAndQuery(file)
        +validate(descriptor, hostCaps)
    }
    class DynamicLibrary {
        +findEntryPoint()
        +close()
    }
    class PluginInstance {
        +configure(payload)
        +evaluateRequest(event)
        +evaluateCookie(event)
        +evaluatePopup(event)
    }
    class SecurityManagerAdapter {
        +publishPolicies(snapshot)
        +checkResourceRequest(event)
        +checkCookie(event)
        +checkPopup(event)
        +stopDispatch()
    }
    class PolicySnapshot {
        <<immutable>>
        +orderedHooks
    }
    class DispatchLease {
        <<RAII>>
        +release()
    }
    class BrowserManager {
        +createChild()
        +preparePopup(openerId, popupId)
        +closeAndDrain()
    }
    class PopupRegistry {
        +reserve(openerId, popupId)
        +onCreated(key, browserId)
        +onAborted(key)
        +onClosed(browserId)
    }
    class CefAdapter {
        +GetResourceRequestHandler()
        +OnBeforePopup()
        +OnBeforePopupAborted()
    }
    class ResourceRequestHandler {
        +OnBeforeResourceLoad()
        +GetCookieAccessFilter()
    }
    class CookieAccessFilter {
        +CanSendCookie()
        +CanSaveCookie()
    }
    class AdBlockPolicy {
        +loadRules()
        +onRequest()
    }
    class AdBlockLoader
    class AdBlockMatcher

    SdkInstance *-- PluginManager
    SdkInstance *-- BrowserManager
    PluginManager *-- PluginLoader
    PluginManager o-- PluginInstance
    PluginInstance *-- DynamicLibrary
    PluginManager --> SecurityManagerAdapter : publish
    SecurityManagerAdapter o-- PolicySnapshot
    SecurityManagerAdapter ..> DispatchLease : acquire
    DispatchLease o-- PolicySnapshot : pin
    PolicySnapshot o-- PluginInstance : pin
    BrowserManager *-- PopupRegistry
    BrowserManager --> CefAdapter : create clients
    CefAdapter --> BrowserManager : weak lifetime link
    CefAdapter --> ResourceRequestHandler : creates
    ResourceRequestHandler --> CookieAccessFilter : supplies
    CefAdapter --> SecurityManagerAdapter : popup
    ResourceRequestHandler --> SecurityManagerAdapter : request
    CookieAccessFilter --> SecurityManagerAdapter : cookie
    PluginInstance ..> AdBlockPolicy : C ABI
    AdBlockPolicy *-- AdBlockLoader
    AdBlockPolicy ..> AdBlockMatcher : evaluate
```

| Lớp / module | Quyền sở hữu và invariant |
| --- | --- |
| `sb_sdk` | Sở hữu runtime, browser manager, plugin manager và chia sẻ security dispatcher với callback CEF. Một SDK instance có tập plugin state riêng. |
| `PluginLoader`, `DynamicLibrary` | Loader tìm module và kiểm tra bảng hàm. `DynamicLibrary` sở hữu một reference `dlopen`, giải phóng bằng `dlclose` sau khi destroy instance. Module khác có thể dùng cùng file qua reference riêng. |
| `PluginManager`, `PluginInstance` | Manager quản lý registry theo ID. Instance giữ opaque state, bản sao bảng hàm đã kiểm tra và handle thư viện đang chứa các hàm đó. State bị hủy trước khi trả reference thư viện. |
| `SecurityManagerAdapter`, `PolicySnapshot` | Adapter giữ tập callback đang bật. Snapshot bất biến giữ tham chiếu mạnh tới instance cần gọi. Lease giữ snapshot từ lúc được nhận vào luồng dispatch đến khi callback trả về. |
| Adapter CEF và `BrowserManager` | CEF adapter chỉ biết dispatcher và dữ liệu CEF. Browser Manager theo dõi browser, cấp client riêng cho popup đã được duyệt và giữ registry trên luồng CEF UI. Callback mạng giữ dispatcher qua tham chiếu mạnh. Liên kết từ CEF adapter về quản lý cửa sổ dùng tham chiếu yếu để tránh vòng sở hữu. |
| `AdBlockPolicy` trong module | Sở hữu `AdBlockLoader`, reuse parser và matcher hiện có. Mỗi request xét một snapshot rule. Thay file thành công công bố snapshot mới. [Loader hiện tại](../secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp#L51) |

Thiết kế dùng **Adapter** ở biên CEF, **Facade** ở Public C API, **Strategy** cho các policy thay thế được trong cùng một hook và **RAII** cho vòng đời thư viện cùng callback. Không đặt lớp C++ hay kiểu CEF trong hợp đồng plugin.

### Thêm tính năng qua hook có sẵn

`PluginManager` nhận module mới qua `sb_plugin_query_v1()`. `PluginInstance` giữ bảng hàm C của module. Khi tính năng được bật, Core đưa các hook mà module đăng ký vào `PolicySnapshot`. `SecurityManagerAdapter` chọn chuỗi xử lý theo **loại sự kiện** và gọi các con trỏ hàm trong chuỗi. Nhờ đó, nhánh xử lý request có thể gọi thêm Tracker hay Script Blocker bằng cùng cơ chế dùng cho AdBlock.

```mermaid
classDiagram
    direction LR
    class PluginManager
    class PluginInstance
    class PolicySnapshot
    class SecurityManagerAdapter
    class PluginDescriptorV1 {
        <<C ABI>>
        +feature_id
        +required_capabilities
        +on_request
        +on_cookie
        +on_popup
    }
    class AdBlockPolicy {
        +onRequest()
    }
    class TrackerPolicy {
        +onRequest()
    }
    class ScriptBlockerPolicy {
        +onRequest()
    }
    class CookieControlPolicy {
        +onCookie()
    }
    class PopupBlockerPolicy {
        +onPopup()
    }

    PluginManager o-- PluginInstance : quản lý theo ID
    PluginInstance *-- PluginDescriptorV1 : giữ bảng hàm
    SecurityManagerAdapter --> PolicySnapshot : chọn chuỗi theo hook
    PolicySnapshot o-- PluginInstance : giữ các instance đang bật
    AdBlockPolicy ..> PluginDescriptorV1 : REQUEST
    TrackerPolicy ..> PluginDescriptorV1 : REQUEST
    ScriptBlockerPolicy ..> PluginDescriptorV1 : REQUEST
    CookieControlPolicy ..> PluginDescriptorV1 : COOKIE_SEND và COOKIE_SAVE
    PopupBlockerPolicy ..> PluginDescriptorV1 : POPUP
```

Các lớp policy nằm trong từng `.so` và cung cấp con trỏ hàm qua descriptor. Cùng một kiểu `PluginInstance` ở Core quản lý cả module đi kèm và module phát hành sau. [Hợp đồng Core → Plugin](#core--plugin)

| Tính năng minh họa | ID và module | Hook dùng lại | Ví dụ quyết định |
| --- | --- | --- | --- |
| AdBlock đi kèm | `adblock` · `libplugin_adblock.so` | `REQUEST` → `on_request()` | Trả `BLOCK` khi URL khớp rule quảng cáo. |
| Tracker Protection | `tracker` · `libplugin_tracker.so` | `REQUEST` → `on_request()` | Chặn tài nguyên bên thứ ba khớp danh sách tracker. |
| Script Blocker | `script` · `libplugin_script.so` | `REQUEST` → `on_request()` | Chặn request có resource type `SCRIPT` từ domain cấu hình. Phạm vi là script tải qua request tài nguyên. |
| Cookie Control | `cookie` · `libplugin_cookie.so` | `COOKIE_SEND`, `COOKIE_SAVE` → `on_cookie()` | Từ chối gửi hoặc lưu cookie bên thứ ba theo cấu hình. |
| Popup Blocker | `popup` · `libplugin_popup.so` | `POPUP` → `on_popup()` | Từ chối popup không có user gesture. Popup được policy cho phép vẫn đi qua kiểm tra cửa sổ của Core. |

**Ví dụ thêm Tracker Protection.** Đội SDK build `libplugin_tracker.so` với ID `tracker` và capability bắt buộc `REQUEST`. Client cài file vào `plugins/`, đặt `features.tracker.enabled` thành `true` trong `features.json` và khởi động lại app. Core kiểm tra ABI, tạo instance và thêm `on_request()` vào snapshot. Khi cả AdBlock, Script Blocker và Tracker bật, chuỗi request minh họa là **adblock → script → tracker**, dừng tại plugin đầu tiên trả `BLOCK`. Cookie và Popup có chuỗi hook riêng. [Cấu hình khởi động](#3-khám-phá-kiểm-tra-và-kích-hoạt) · [Quy tắc điều phối](#4-điều-phối-callback-và-số-đếm)

Tính năng dùng được dữ liệu và hành động của ABI v1 có thể phát hành riêng. Nếu muốn Script Blocker can thiệp JavaScript inline hoặc chặn thực thi sau khi tải, Core cần cung cấp thêm điểm tích hợp vì hook `REQUEST` chỉ thấy request tài nguyên.

## 2. Hai ranh giới C ABI

### App → Core

| Entry point | Hợp đồng v1 |
| --- | --- |
| `sb_sdk_create()` | Giữ layout `sb_sdk_config_t`. Với browser SDK động, khám phá thư mục plugin trước khi trả handle để app cũ có thể nạp rule trước khi chạy CEF. |
| `sb_sdk_get_feature_count()`, `sb_sdk_get_feature_info()` | Liệt kê module đã nạp hợp lệ theo ID tăng dần. Danh sách giữ nguyên trong phiên, kể cả khi đổi trạng thái bật/tắt. `info` dùng cấu trúc có kích thước công bố và buffer của caller cho ID, version và capability. |
| `sb_sdk_feature_set_enabled()` | Nhận ID và `enabled` giá trị 0 hoặc 1. Core serialize thay đổi trên luồng host và công bố snapshot hook mới. |
| `sb_sdk_feature_configure()` | Nhận ID và dữ liệu JSON UTF-8 có kích thước. Plugin xác nhận phiên bản schema. Thành công áp dụng cho phiên hiện tại. |
| `sb_sdk_feature_get_stats()` | Đọc thống kê JSON có schema từ plugin nếu đã công bố hỗ trợ. Caller hỏi kích thước và cấp buffer. Nếu số byte thay đổi trước lượt đọc, API trả kích thước mới để caller thử lại. |
| `sb_sdk_adblock_*` | Chuyển cấu hình file và toggle tới ID `adblock`. Giữ cấu trúc thống kê và hành vi tích lũy hiện tại. Plugin thiếu thì báo `SB_ERROR_STATE`. |

API mới gọi trên luồng đã tạo SDK, cùng luồng host dùng cho vòng đời CEF. Các thao tác đổi trạng thái hoặc cấu hình có hiệu lực trong phiên. Cấu hình bền vững tới từ `features.json`. Giữ mã lỗi C API cũ và dùng chúng nhất quán. Tham số thiếu hoặc dữ liệu sai dùng `SB_ERROR_ARGUMENT`, tính năng không khả dụng dùng `SB_ERROR_STATE`, lỗi file dùng `SB_ERROR_IO` và gọi sai luồng dùng `SB_ERROR_THREAD`. Với API buffer mới, định nghĩa mã buffer thiếu riêng mà giữ nguyên các giá trị đã phát hành. [Kiểu public hiện có](../secure-browser-sdk/include/secure_browser/secure_browser.h)

### Core → Plugin

Theo thiết kế ABI v1.0, target CMake `MODULE` export một entry point C.

```c
sb_plugin_status_t sb_plugin_query_v1(const sb_plugin_host_v1* host,
                                      sb_plugin_descriptor_v1* out,
                                      uint32_t out_capacity);
```

| Kiểu hoặc slot | Field và quy ước cần đóng băng |
| --- | --- |
| `sb_plugin_host_v1` | `struct_size`, ABI major/minor, capability bitmask, host context opaque và slot ghi log. Bảng host được Core giữ sống tới khi instance bị destroy. |
| `sb_plugin_descriptor_v1` | `struct_size` là số byte trả về, ABI major/minor, `min_host_minor`, ID, phiên bản module, bitmask capability bắt buộc, bitmask hook và các con trỏ hàm. Core cấp buffer zero-initialized. Plugin ghi tối đa `out_capacity` byte. |
| `create` và `destroy` | `create(host, out_instance)` tạo state riêng. Lỗi phải để handle null hoặc tự dọn phần tạo dở. `destroy(instance)` chỉ chạy sau khi mọi hook đã hoàn tất. |
| `configure` và `get_stats` | `config_formats` công bố các định dạng plugin nhận, và slot `configure` bắt buộc khi mask khác 0. JSON UTF-8 dùng cho cấu hình chung. Định dạng `RULE_PATH_UTF8` phục vụ hàm nạp rule AdBlock hiện có. Slot `get_stats` tùy chọn và ghi JSON vào buffer của Core. |
| `on_request`, `on_cookie`, `on_popup` | `int32_t hook(instance, const event*, uint32_t* decision)`. Status xử lý tách khỏi decision. Event có `struct_size`, thuộc Core và có hiệu lực trong lần gọi. |

Core chấp nhận module khi major khớp, `min_host_minor` nằm trong khả năng host, descriptor đủ phần bắt buộc và tất cả capability yêu cầu đều có. Slot hook ứng với bit đã bật phải có con trỏ hợp lệ. Kiểm tra kích thước trước khi đọc từng field. Trong cùng major, chỉ nối field ở cuối struct và dùng capability để thương lượng field mới. Chuỗi và buffer ABI dùng con trỏ kèm chiều dài, field số dùng kiểu C có kích thước cố định. Core sao chép ID và version khi đăng ký. Kiểu STL, CEF handle và exception C++ nằm bên trong bên triển khai. Dữ liệu Core mượn từ plugin được sao chép trước khi module có thể bị giải phóng.

| Event | Dữ liệu cần có trong v1 |
| --- | --- |
| `RequestEvent` | Browser ID, URL, initiator origin nếu có, resource type và party. Tài nguyên hoặc ngữ cảnh chưa xác định có giá trị `UNKNOWN`. |
| `CookieEvent` | Browser ID nếu có, URL, initiator origin, party, chiều gửi hoặc lưu, cookie domain, path, cờ secure/HttpOnly và thuộc tính SameSite. V1 chỉ cung cấp metadata phục vụ policy. |
| `PopupEvent` | ID browser mở, popup ID, URL opener, URL đích, disposition, cờ user gesture và chế độ browser để Core đánh giá khả năng tạo cửa sổ. |

Định nghĩa `PASS`, `BLOCK` và `ALLOW` trong ABI v1 bằng số ổn định. `ALLOW` ở mức plugin chỉ dùng cho popup và là yêu cầu cho phép. Với request và cookie, hook trả `PASS` hoặc `BLOCK`. Status lỗi hoặc decision ngoài hợp đồng được ghi chẩn đoán và xem như `PASS`. Popup thiếu quyết định cho phép hợp lệ đi theo mặc định chặn. Native plugin crash vẫn có thể làm hỏng tiến trình, nên Core chỉ nạp module đã được tin cậy khi cài.

## 3. Khám phá, kiểm tra và kích hoạt

Core động lấy prefix từ đường dẫn của chính thư viện đã nạp, ví dụ dùng `dladdr()` với một địa chỉ nội bộ thuộc Core. Loader tạo đường dẫn tuyệt đối đến `plugins/`, quét một lần lúc startup và chấp nhận file thường nằm trong thư mục cài đặt do bên triển khai quản lý. Danh sách ứng viên được sắp theo tên file để chẩn đoán ổn định. Core dành một lượt kiểm tra descriptor và tìm ID trùng trước khi tạo instance. Tất cả module có cùng ID trùng bị từ chối. Module phải được xác thực trước bước cài vì constructor của thư viện có thể chạy ngay trong `dlopen()`, trước lượt thương lượng ABI. [Linux dladdr](https://man7.org/linux/man-pages/man3/dladdr.3.html) · [Linux dlopen](https://man7.org/linux/man-pages/man3/dlopen.3.html) · [Linux dlsym](https://man7.org/linux/man-pages/man3/dlsym.3.html)

```mermaid
sequenceDiagram
    participant App as App
    participant API as Public C API
    participant Manager as PluginManager
    participant Loader as PluginLoader
    participant SO as Module .so
    participant Dispatch as SecurityManagerAdapter

    App->>API: sb_sdk_create()
    API->>Manager: loadInstalledPlugins()
    loop Mỗi ứng viên trong plugins/
        Manager->>Loader: openAndQuery(file)
        Loader->>SO: dlopen() và dlsym(sb_plugin_query_v1)
        Loader->>SO: query_v1(host, out, capacity)
        SO-->>Loader: Descriptor và bảng hàm
        Loader-->>Manager: Descriptor hợp lệ hoặc lỗi nạp
    end
    Manager->>Manager: Từ chối ID trùng rồi đọc features.json
    loop Mỗi module đủ điều kiện
        Manager->>SO: create() và configure() nếu có cấu hình
        alt Cấu hình hợp lệ và client đã bật
            Manager->>Manager: Thêm hook vào snapshot đang xây
        else Module tắt hoặc cấu hình lỗi
            Manager->>Manager: Giữ ngoài chuỗi thực thi và báo lỗi nếu có
        end
    end
    Manager->>Dispatch: publishPolicies(snapshot)
    API-->>App: SDK handle
```

Mẫu cấu hình do client quản lý. `config` bên trong mỗi ID có schema của plugin. Ví dụ dưới đây minh họa tính năng Cookie đã được cài ở một đợt sau.

```json
{
  "schema": 1,
  "features": {
    "cookie": {
      "enabled": true,
      "config": { "schema": 1, "block_third_party": true }
    }
  }
}
```

Thiếu file cấu hình dùng mặc định tắt. File sai schema báo lỗi startup và dùng cấu hình mặc định tắt cho các plugin. Entry có ID chưa cài ghi chẩn đoán. Với module đã nạp, cấu hình lỗi lúc startup giữ module ở trạng thái tắt. Khi chuyển qua API trong runtime, validate thất bại giữ nguyên snapshot đang hoạt động. Core dùng snapshot trong bộ nhớ để quyết định từng request.

```mermaid
stateDiagram-v2
    [*] --> Discovered
    Discovered --> Rejected : ABI, capability, ID hoặc create lỗi
    Discovered --> Disabled : create thành công
    Disabled --> Enabled : áp dụng cấu hình hợp lệ và bật
    Enabled --> Disabled : tắt
    Enabled --> Enabled : configure thành công, thay snapshot
    Disabled --> Released : destroy lúc shutdown
    Enabled --> Released : ngừng dispatch rồi destroy
    Rejected --> [*]
    Released --> [*]
```

Từ chối một module không làm hỏng registry của các module khác. Trạng thái `Disabled` vẫn giữ instance và thư viện đã nạp. Tính năng có hiệu lực khi snapshot hook mới được publish.

## 4. Điều phối callback và số đếm

Chuỗi hook được nhóm theo sự kiện. Trong hook request, `adblock` chạy đầu tiên để giữ ngữ nghĩa bộ đếm tương thích. Các plugin khác được xét theo ID tăng dần. Với request và cookie, gặp `BLOCK` thì dừng. Với popup, chỉ mở khi có ít nhất một kết quả `ALLOW`, không có `BLOCK` và Core chấp nhận mở cửa sổ trong chế độ đó.

```mermaid
sequenceDiagram
    participant CEF as CEF I/O
    participant Adapter as ResourceRequestHandler
    participant Dispatch as SecurityManagerAdapter
    participant Ads as AdBlock instance

    CEF->>Adapter: OnBeforeResourceLoad(request)
    Adapter->>Dispatch: checkResourceRequest(event)
    Dispatch->>Dispatch: Lấy DispatchLease và snapshot hiện hành
    alt AdBlock bật trong snapshot
        Dispatch->>Ads: on_request(event)
        Ads-->>Dispatch: BLOCK hoặc PASS
    else AdBlock tắt
        Dispatch->>Dispatch: Ghi nhận lượt request đi qua AdBlock
    end
    alt AdBlock chặn
        Dispatch->>Dispatch: Tăng Blocked của AdBlock
        Dispatch-->>Adapter: BLOCK
        Adapter-->>CEF: RV_CANCEL
    else Request đi qua AdBlock
        Dispatch->>Dispatch: Tăng Allowed của AdBlock và xét hook còn lại
        Dispatch-->>Adapter: Quyết định cuối cùng
        Adapter-->>CEF: RV_CONTINUE hoặc RV_CANCEL
    end
```

`sb_sdk_adblock_get_request_stats()` vẫn trả thống kê theo SDK instance, gồm cả lượt request quan sát được khi AdBlock đang tắt. Tắt chỉ thay vị trí AdBlock trong snapshot, nên giữ tổng Blocked đã có. Nếu plugin request khác chặn sau đó thì đó là quyết định của plugin kia. Luồng AdBlock bỏ qua trường hợp CEF truyền request null như hiện tại. Hook cookie và popup có thống kê riêng qua API chung. [Bộ đếm hiện tại](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L51) · [Luồng trạng thái Qt](qt-sdk-adblock-flow.md)

```mermaid
sequenceDiagram
    participant CEF as CEF I/O
    participant Filter as CookieAccessFilter
    participant Dispatch as SecurityManagerAdapter
    participant Policy as Cookie plugin

    CEF->>Filter: CanSendCookie() hoặc CanSaveCookie()
    Filter->>Dispatch: checkCookie(event)
    Dispatch->>Policy: on_cookie() nếu đã bật
    Policy-->>Dispatch: PASS hoặc BLOCK
    Dispatch-->>Filter: Quyết định cuối
    Filter-->>CEF: false nếu chặn, true nếu cho CEF tiếp tục
```

`GetCookieAccessFilter()` cung cấp filter của Core cho các request đi qua hook này. Khi chưa bật Cookie Control, filter vẫn dùng cùng đường dispatch và trả theo xử lý mặc định. Mỗi callback gửi hoặc lưu lấy snapshot đang hoạt động tại thời điểm callback bắt đầu.

```mermaid
sequenceDiagram
    participant CEF as CEF UI
    participant Adapter as CefAdapter
    participant Dispatch as SecurityManagerAdapter
    participant Manager as BrowserManager

    CEF->>Adapter: OnBeforePopup(opener, popupId, targetUrl)
    Adapter->>Dispatch: checkPopup(event)
    Dispatch-->>Adapter: Quyết định của các plugin
    alt Cho phép và Core quản lý được chế độ này
        Adapter->>Manager: preparePopup(openerId, popupId)
        Manager-->>Adapter: Cấu hình cửa sổ native và client riêng
        Adapter-->>CEF: false để CEF tạo popup
        alt Tạo thành công
            CEF->>Manager: Popup client chuyển OnAfterCreated()
            CEF->>Manager: Popup client chuyển OnBeforeClose() khi đóng
        else CEF hủy tạo
            CEF->>Adapter: OnBeforePopupAborted(opener, popupId)
            Adapter->>Manager: Bỏ mục pending
        end
    else Chặn hoặc Core chưa hỗ trợ
        Adapter-->>CEF: true để hủy popup
    end
```

Mục popup chờ tạo dùng cặp khóa `openerBrowserId` và `popupId`. Client riêng mang khóa đó nên khi popup được tạo, Browser Manager chuyển mục sang trạng thái mở theo browser ID đã cấp. Thiết kế xóa mục chờ khi tạo bị hủy hoặc opener đóng. Nếu popup xuất hiện sau lúc browser bắt đầu đóng, Core lập tức đóng popup đó. Những popup này không thay thế browser handle chính đang được app giữ. [Callback vòng đời hiện tại](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L23)

## 5. Quyền sở hữu qua các luồng và shutdown

| Thao tác | Luồng và đồng bộ |
| --- | --- |
| Nạp module, `create`, cấu hình, bật/tắt | Luồng host. Chuẩn bị policy/snapshot mới trước khi publish. Slot `configure` của plugin phải an toàn khi hook cũ vẫn đọc cấu hình. |
| Lấy snapshot | CEF I/O hoặc CEF UI. Khóa ngắn bảo vệ thao tác nhận lease, tăng số callback đang chạy và lấy tham chiếu snapshot cùng lúc. Nhả khóa trước khi gọi plugin. |
| Xét rule hoặc policy | Đồng bộ tại callback CEF. Dùng cấu hình bất biến trong bộ nhớ và bộ đếm atomic khi cần. Hook không được chờ luồng host, đọc file hoặc gọi ngược API điều khiển browser trong lần xét. |
| Kết thúc callback | Lease thả các reference của snapshot trước khi giảm số callback đang chạy. Instance giữ module trong suốt lần gọi. Tắt plugin có hiệu lực với các lease nhận sau lúc publish. |
| Quản lý popup | CEF UI. Registry chỉ thay đổi trên luồng này. Các sự kiện tài nguyên dùng dữ liệu snapshot, độc lập với vòng đời registry cửa sổ. |

```mermaid
sequenceDiagram
    participant App as App trên luồng host
    participant Core as BrowserManager và CefRuntime
    participant Dispatch as SecurityManagerAdapter
    participant Plugin as PluginManager và PluginInstance

    App->>Core: sb_browser_close()
    Core->>Core: Chặn mở popup mới và yêu cầu đóng browser/popup
    loop Poll đến khi tất cả browser đã đóng
        App->>Core: sb_runtime_poll()
    end
    App->>Core: sb_browser_release() rồi sb_runtime_shutdown()
    Core->>Dispatch: stopDispatch() và ngừng cấp lease
    Core->>Core: CefShutdown()
    App->>Plugin: sb_sdk_destroy()
    Plugin->>Dispatch: Đảm bảo lease đang chạy đã hoàn tất
    Plugin->>Plugin: destroy() từng instance và dlclose()
```

Luồng đóng cửa sổ tiếp tục poll CEF khi đang chờ vòng đời browser và popup. Core ngừng cấp lease trước khi shutdown CEF. Việc chờ mã plugin hoàn tất diễn ra ngoài callback và sau khi CEF shutdown. Nếu SDK chưa từng chạy CEF, `sb_sdk_destroy()` vẫn dừng dispatch và giải phóng các module đã nạp. [Luồng đóng browser hiện tại](../secure-browser-client-qt/ui/mainwindow.cpp#L258) · [C API shutdown hiện tại](../secure-browser-sdk/src/api/browser_api.cpp#L97)

## 6. Ánh xạ triển khai và kiểm thử

| Vị trí đề xuất | Công việc |
| --- | --- |
| `include/secure_browser/features.h` | API chung dành cho app. Public API browser và AdBlock giữ trong header hiện tại. |
| `include/secure_browser_plugin/plugin_abi.h` | Kiểu, capability, entry point và bảng hàm cho đội build plugin. |
| `src/plugin_manager/` | Loader Linux, quản lý instance, đọc cấu hình, kiểm tra ABI và dọn plugin. |
| `src/security_manager/`, `src/cef_adapter/`, `src/browser_manager/` | Dispatcher, adapter sự kiện, cookie filter và quản lý popup. |
| `plugins/adblock/` | Di chuyển loader, parser, matcher hiện có rồi nối với `sb_plugin_query_v1`. |

1. **ABI và loader.** Biên dịch header bằng C và C++. Kiểm tra các struct size tối thiểu, major lệch, minor tối thiểu, thiếu capability, duplicate ID, lỗi dependency và module config sai.
2. **Hành vi và đồng thời.** Chạy lại test SDK 2.4 cho rule và thống kê. Thêm test disable khi callback đang chạy, reload giữ snapshot cũ khi lỗi, nhiều instance SDK và destroy sau khi lease đã thoát.
3. **CEF.** Test cookie gửi/lưu, popup chặn và popup được cho phép, popup bị hủy và shutdown với popup còn chờ. Xác nhận luồng request vẫn trả `RV_CANCEL` hoặc `RV_CONTINUE` đúng.
4. **Binary phát hành.** Build Cookie/Popup từ header ABI đã công bố và test trên đúng Core, CEF, executable đã đóng băng. Kiểm tra checksum cùng khả năng bật tính năng bằng file cấu hình, rồi rollback bằng lần khởi động sau. [Điều kiện nghiệm thu ở HLD](plugin-sdk-hld.md#5-điều-kiện-phát-hành)
