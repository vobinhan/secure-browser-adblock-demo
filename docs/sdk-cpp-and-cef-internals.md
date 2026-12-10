# C++ trong Secure Browser SDK và luồng quản lý CEF

> Tài liệu lưu lại thiết kế và kiểm thử của SDK 1.x. SDK 2.0 đã gỡ AdBlock. Dùng [hướng dẫn build hiện tại](build-commands.md) và [bối cảnh dự án](../PROJECT_CONTEXT.md) khi làm việc với source hiện tại. [Mã nguồn SDK 1.x](https://github.com/vobinhan/secure-browser-adblock-demo/tree/54abf3320c8d6c0e0a1c55f82868f7b98f462d00).

Phạm vi đếm là mã C++ do dự án quản lý trong SDK, Qt client và các ví dụ. Số liệu tính theo chỗ khai báo hoặc định nghĩa trong source, không tính thư viện CEF bên thứ ba, file sinh lúc build và ví dụ trong Markdown. Những chỗ khớp nằm trong `secure-browser-sdk/src/`.

| Nội dung | Số lượng trong source |
| --- | --- |
| `std::atomic<T>` | **4 biến**. Ngoài ra có **1 biến `std::shared_ptr`** được truy cập bằng `std::atomic_load()` và `std::atomic_store()`. |
| `explicit` | **6 constructor**. |
| `noexcept` | **5 hàm**, với **7 lần viết** từ khóa vì hai hàm được khai báo trong header và định nghĩa trong `.cpp`. |
| `std::optional<T>` | **2 hàm trả về optional**, với **4 lần viết** kiểu này ở khai báo và định nghĩa. |

## 1. Atomic bảo vệ dữ liệu dùng giữa các thread

| Biến | Dùng ở đâu và giải quyết gì | Nếu dùng biến thường với cùng cách truy cập |
| --- | --- | --- |
| `AdBlockEngine::m_isEnabled` — `std::atomic<bool>` | `setEnabled()` ghi trạng thái từ C API. `checkRequest()` đọc trạng thái trước khi xét rule. Một request lấy trạng thái tại lúc gọi `load()`, còn công tắc có thể được đổi trong khi request đang chạy. | Thread UI và thread xử lý request có thể ghi và đọc `bool` đồng thời. Đây là data race, dẫn tới hành vi không xác định theo C++. [Khai báo](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.h#L20) · [Đọc và ghi](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L13) |
| `AdBlockEngine::m_blockedCount` — `std::atomic<uint64_t>` | `checkRequest()` dùng `fetch_add(1, std::memory_order_relaxed)` khi kết quả là `BLOCK`. `getStats()` đọc số liệu từ thread gọi C API. | Hai request có thể cùng lấy giá trị `10`, cùng tính `11` rồi ghi `11`, làm mất một lượt tăng trong một biểu hiện có thể gặp của data race. Việc UI đọc trong lúc có thread ghi cũng là data race. [Khai báo](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.h#L21) · [Cập nhật](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L19) |
| `AdBlockEngine::m_allowedCount` — `std::atomic<uint64_t>` | Tăng ở nhánh `ALLOW`, kể cả lúc AdBlock tắt. Cùng dùng `fetch_add()` để cộng dồn các request song song. | Các lượt tăng đồng thời có thể bị mất và việc đọc đồng thời với ghi có thể gây hành vi không xác định. [Khai báo](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.h#L22) · [Cập nhật và đọc](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L19) |
| `g_hasStartedCef` — `std::atomic<bool>` | Sau các bước kiểm tra cấu hình, `initialize()` gọi `exchange(true)`. Chỉ caller thấy giá trị cũ là `false` mới đi tiếp tới `CefInitialize()`. Cờ được dùng chung bởi các SDK instance trong cùng bản SDK đang chạy. | Với `if (!flag)` rồi `flag = true`, hai lời gọi đồng thời có thể cùng qua bước kiểm tra. Nếu dùng `bool` thường, truy cập đó còn tạo data race. Với atomic, cần giữ `exchange()` thành một thao tác đọc và đặt. [Khai báo cờ](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L10) · [Kiểm tra một lần](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L71) |
| `RuleStore::m_rules` — `std::shared_ptr<const RuleSet>` | Parser dựng bộ rule riêng trước. Khi thành công, `publishSnapshot()` gọi `std::atomic_store()`. Mỗi request dùng `getSnapshot()` và giữ một bản sao `shared_ptr` đến hết lần đối sánh, kể cả khi bộ rule mới đã được công bố. | Gán và sao chép đồng thời **cùng một biến `m_rules`** bằng phép gán thường tạo data race. Cơ chế đếm tham chiếu của `shared_ptr` cho phép các bản sao khác nhau cùng sở hữu đối tượng, nhưng mỗi lần đọc hoặc thay cùng biến `m_rules` vẫn cần đồng bộ riêng. [RuleStore](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rules.h#L27) · [Nạp và dùng snapshot](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L4) |

Hai bộ đếm dùng `memory_order_relaxed` vì giá trị thống kê chỉ cần thao tác đọc và tăng nguyên tử trên từng bộ đếm. SDK đọc hai giá trị riêng, nên một request có thể xen giữa hai lần đọc. Công tắc, `exchange()` và snapshot dùng thứ tự mặc định của các phép atomic tương ứng. Hợp đồng C API cho phép các thao tác AdBlock đồng thời khi handle còn sống. Caller chịu trách nhiệm dừng và chờ các luồng trước khi hủy handle. [Bộ đếm](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L13) · [Hợp đồng AdBlock](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/include/secure_browser/adblock.h#L25) · [Hợp đồng hủy SDK](../secure-browser-sdk/include/secure_browser/secure_browser.h#L35)

Có thể dùng biến thường nếu mọi truy cập cùng tuân theo một mutex hoặc chỉ diễn ra trên một thread. `m_isPumping` và `RuntimeApp::m_isReady` của CEF đi theo mô hình main/UI thread hiện tại. `getThreadStatus()` kiểm tra hợp đồng gọi API và phát hiện re-entry trong khi poll. Các caller vẫn phải tuân theo yêu cầu về thread và vòng đời được công bố trong header. [Trạng thái runtime](../secure-browser-sdk/src/cef_runtime/runtime.h#L27) · [Kiểm tra thread](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L80) · [Hợp đồng runtime](../secure-browser-sdk/include/secure_browser/browser.h#L105)

## 2. Sáu constructor dùng `explicit`

`explicit` ngăn compiler dùng constructor làm phép chuyển kiểu ngầm. Khởi tạo trực tiếp như `sb_sdk sdk(true)` hoặc `std::make_unique<sb_sdk>(true)` vẫn hợp lệ. Nếu bỏ `explicit`, các ví dụ copy-initialization dưới đây có thể biên dịch và vô tình tạo một đối tượng SDK mới tại chỗ nhận tham số hoặc gán giá trị.

| Constructor | Trách nhiệm | Ví dụ phép chuyển được ngăn |
| --- | --- | --- |
| `sb_sdk(bool)` | Dựng SDK instance và chuyển trạng thái AdBlock ban đầu tới `m_security`. | `sb_sdk sdk = true;` [SDK instance](../secure-browser-sdk/src/sdk_core/sdk_instance.h#L11) |
| `SecurityManager(bool)` | Khởi tạo engine AdBlock do manager sở hữu. | `sb::SecurityManager security = false;` [SecurityManager](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/security/security_manager.h#L7) |
| `AdBlockEngine(bool)` | Khởi tạo cờ nguyên tử bật/tắt của engine. | `sb::adblock::AdBlockEngine engine = true;` [AdBlockEngine](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.h#L9) |
| `RuntimeApp(RuntimeMode)` | Gắn chế độ runtime cho đối tượng callback `CefApp`. | `RuntimeApp app = RuntimeMode::X11Child;` [RuntimeApp](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L13) |
| `AdBlockRequestHandler(SecurityManager&)` | Tạo handler CEF cho request và giữ tham chiếu tới manager của SDK. | `AdBlockRequestHandler handler = security;` [Request handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L19) |
| `sb_browser(CefRefPtr<sb::CefAdapter>)` | Tạo wrapper cho opaque browser handle và giữ một tham chiếu tới adapter. | `sb_browser browser = adapterRef;` với `adapterRef` có kiểu `CefRefPtr<sb::CefAdapter>`. [Browser wrapper](../secure-browser-sdk/src/browser_manager/browser_manager.h#L6) |

Trong luồng hiện tại, `sb_sdk_create()` đã gọi constructor trực tiếp bằng `std::make_unique`. Điều kiện `!config || config->enable_adblock != 0` quyết định giá trị `bool` được truyền xuống. Bỏ `explicit` sẽ mở thêm các cách gọi ngầm ở C++, còn đường gọi đang dùng vẫn khởi tạo với cùng giá trị. `explicit` cũng cho phép chuyển đối số theo quy tắc C++ trong lời gọi trực tiếp, ví dụ `sb_sdk(1)` vẫn chuyển `1` sang `bool`. [Tạo handle SDK](../secure-browser-sdk/src/api/sdk_api.cpp#L6)

## 3. Năm hàm dùng `noexcept`

`noexcept` công bố rằng exception C++ sẽ không thoát khỏi hàm. Nếu một exception vẫn thoát khỏi thân hàm, C++ gọi `std::terminate()`. Vì vậy các chỗ dưới đây dùng `noexcept` cho thao tác truy cập trạng thái đơn giản.

| Hàm | Logic và mục đích của cam kết |
| --- | --- |
| `SecurityManager::getAdBlock()` | Trả tham chiếu tới `m_adBlock` đã tồn tại để gọi trực tiếp vào engine. [SecurityManager](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/security/security_manager.h#L11) |
| `RuleStore::getSnapshot()` | Lấy bản sao `shared_ptr<const RuleSet>` bằng `std::atomic_load()`, giữ snapshot sống cho request. [Đọc snapshot](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rules.h#L29) |
| `RuleStore::publishSnapshot()` | Dùng `std::atomic_store()` để thay bộ rule sau khi parser hoàn tất. [Công bố snapshot](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rules.h#L33) |
| `AdBlockEngine::setEnabled()` | Ghi giá trị vào `m_isEnabled` bằng `store()`. [Khai báo](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.h#L15) · [Định nghĩa](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L27) |
| `AdBlockEngine::getStats()` | Đọc hai atomic counter và trả một `sb_adblock_stats_t` theo giá trị. [Khai báo](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.h#L16) · [Định nghĩa](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L31) |

Nếu bỏ `noexcept` đúng ở cả khai báo và định nghĩa, logic hiện tại của năm hàm vẫn chạy như cũ. Thay đổi nằm ở hợp đồng C++ và việc compiler xem các lời gọi này là có thể ném. Nếu sau này hàm ném exception, exception có thể lan lên caller. Hai C API `sb_adblock_set_enabled()` và `sb_adblock_get_stats()` gọi engine trực tiếp, nên hợp đồng này đặc biệt quan trọng ở ranh giới C/C++. Các C API nạp và xét rule có `try/catch (...)` để chuyển exception thành `SB_ERROR_INTERNAL`. [Các điểm vào C API](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L22)

## 4. Hai hàm dùng `std::optional`

`std::optional<T>` biểu diễn một kết quả có thể có giá trị `T` hoặc rỗng (`std::nullopt`). Caller kiểm tra trước khi dùng `->` hoặc `*`. Hai hàm đều khai báo trong `url.h` và định nghĩa trong `url.cpp`. [Khai báo](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/url.h#L14)

| Hàm | Giá trị trả về | Caller dùng thế nào |
| --- | --- | --- |
| `normalizeHost()` → `std::optional<std::string>` | Host hợp lệ đã chuẩn hóa về chữ thường ASCII và bỏ một dấu chấm cuối nếu có. Trả `nullopt` nếu host hoặc nhãn không hợp lệ. | `addRule()` bỏ lần nạp khi rule có domain sai. `parseUrl()` dừng phân tích URL nếu phần host không hợp lệ. [Chuẩn hóa host](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/url.cpp#L47) · [Kiểm tra domain của rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp#L48) |
| `parseUrl()` → `std::optional<Url>` | `Url` chứa host và khóa URL nếu caller yêu cầu. Trả `nullopt` với đầu vào ngoài định dạng được hỗ trợ, ví dụ scheme khác HTTP(S), host sai, có userinfo hoặc port ngoài phạm vi. | Parser coi URL rule không phân tích được là rule lỗi. `matchRequest()` trả `ALLOW` cho URL request không phân tích được. Với URL hợp lệ, matcher dùng host và chỉ xây khóa đầy đủ khi có rule URL cần nó. [Phân tích URL](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/url.cpp#L83) · [Kiểm tra URL của rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp#L30) · [Đánh giá request](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp#L26) |

Nếu dùng biến kiểu `T` thường thì cần thêm một cách truyền trạng thái thất bại. Một lựa chọn hợp lệ là trả `bool` và dùng tham số đầu ra, nhưng caller phải giữ và kiểm tra hai giá trị. Nếu dùng đối tượng rỗng làm dấu hiệu lỗi, caller phải thuộc quy ước rỗng của từng trường. Ví dụ `Url::m_key` có thể rỗng dù URL hợp lệ khi matcher chỉ cần host. Kiểu optional cho phép parser và matcher quyết định cách xử lý từ cùng một kết quả. [Kiểu `Url`](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/url.h#L9) · [Tạo khóa URL khi cần](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/url.cpp#L133)

## 5. `runtime.cpp` — khởi tạo, chạy vòng lặp và dừng CEF

`CefRuntime` quản lý trạng thái của CEF trên thread đã khởi tạo. `RuntimeApp` là đối tượng CEF giữ bằng `CefRefPtr`, cung cấp callback ở cấp ứng dụng và browser process. `BrowserManager` chỉ được dùng để tạo browser sau khi runtime báo ready. [Kiểu runtime](../secure-browser-sdk/src/cef_runtime/runtime.h#L11) · [Điều kiện tạo browser](../secure-browser-sdk/src/api/browser_api.cpp#L143)

| Hàm | Logic và vấn đề giải quyết |
| --- | --- |
| `RuntimeApp::RuntimeApp(mode)` | Lưu `RuntimeMode` bất biến để callback cấu hình đúng chế độ. Cờ ready ban đầu là `false`. [RuntimeApp](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L13) |
| `RuntimeApp::GetBrowserProcessHandler()` | Trả `this` dưới dạng `CefRefPtr<CefBrowserProcessHandler>`. CEF dùng handler này để gọi các callback của browser process. [Handler](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L17) |
| `RuntimeApp::OnBeforeCommandLineProcessing()` | Bỏ qua khi `processType` có giá trị. Với browser process, mode `OffScreen` thêm `ozone-platform=headless` và `disable-gpu`, mode `X11Child` thêm `ozone-platform=x11`, còn `Windowed` giữ cấu hình CEF mặc định ở bước này. [Cờ theo mode](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L19) |
| `RuntimeApp::OnContextInitialized()` | Đặt `m_isReady = true` khi CEF báo context browser đã sẵn sàng. Tách thời điểm CEF nhận khởi tạo thành công khỏi thời điểm caller có thể tạo browser. [Callback ready](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L30) |
| `RuntimeApp::isReady()` | Trả cờ do callback trên cập nhật để `CefRuntime` đọc. [Đọc cờ ready](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L31) |
| `CefRuntime::CefRuntime()` | Dùng constructor mặc định. `m_app` ban đầu trống, `m_isPumping` là `false`, mode mặc định là `OffScreen`. `initialize()` là điểm bắt đầu CEF. [Constructor](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L39) · [Giá trị ban đầu](../secure-browser-sdk/src/cef_runtime/runtime.h#L27) |
| `CefRuntime::~CefRuntime()` | Dùng destructor mặc định để hủy các member. Lời gọi `CefShutdown()` nằm ở `shutdown()`, nên C API yêu cầu dừng runtime trước khi hủy SDK. [Destructor](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L40) · [Điều kiện hủy SDK](../secure-browser-sdk/src/api/sdk_api.cpp#L21) |
| `CefRuntime::initialize()` | Kiểm tra bốn đường dẫn tuyệt đối cho subprocess, resources, locales và cache. Kiểm tra helper có thể thực thi, thư mục tài nguyên và `DISPLAY` nếu là X11 child. Điền `CefSettings`, bật `windowless_rendering_enabled` cho OSR và giới hạn lời gọi `CefInitialize()` bằng `exchange(true)`. Khi thành công, lưu thread, app và mode. [Kiểm tra và tạo runtime](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L42) |
| `CefRuntime::getThreadStatus()` | Trả `SB_ERROR_STATE` nếu thiếu `m_app`, hoặc đang trong một lượt pump. Trả `SB_ERROR_THREAD` nếu caller khác thread khởi tạo. Các kiểm tra chạy theo thứ tự `m_app` → thread → `m_isPumping`. [Kiểm tra trạng thái](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L80) |
| `CefRuntime::poll()` | Kiểm tra trạng thái, đặt `m_isPumping`, gọi `CefDoMessageLoopWork()` một lượt rồi bỏ cờ. Ghi `isReady` từ `RuntimeApp`. Qt dùng timer 10 ms để phối hợp event loop Qt và CEF trên cùng thread. [Pump CEF](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L89) · [Timer Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L65) |
| `CefRuntime::shutdown()` | Kiểm tra thread và trạng thái, gọi `CefShutdown()` rồi bỏ `m_app`. Public API kiểm tra `BrowserManager::hasBrowser()` trước khi tới đây. Cờ `g_hasStartedCef` vẫn giữ giá trị `true` trong vòng đời process. [Dừng runtime](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L100) · [Điều kiện shutdown](../secure-browser-sdk/src/api/browser_api.cpp#L97) |
| `CefRuntime::isInitialized()` | Kiểm tra `m_app != nullptr`. `sb_sdk_destroy()` dùng kết quả để tránh hủy handle trong khi runtime còn được giữ. [Runtime initialized](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L108) · [Điểm hủy SDK](../secure-browser-sdk/src/api/sdk_api.cpp#L21) |
| `CefRuntime::isReady()` | Kiểm tra `m_app` và cờ ready để các hàm tạo browser chỉ đi tiếp sau khi context sẵn sàng. [Ready](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L112) · [Điều kiện OSR](../secure-browser-sdk/src/api/browser_api.cpp#L105) |
| `CefRuntime::getMode()` | Trả mode đã lưu. API tạo browser và resize dùng nó để chọn đúng chế độ, ví dụ resize cửa sổ con yêu cầu `X11Child`. [Mode](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L116) · [Điều kiện resize](../secure-browser-sdk/src/api/browser_api.cpp#L162) |

`g_hasStartedCef` chỉ được đặt sau các kiểm tra đầu vào và việc dựng app. Nếu `CefInitialize()` đã được gọi và trả `false`, hàm trả `SB_ERROR_INTERNAL` và cờ vẫn giữ `true`. Vì vậy lỗi kiểm tra cấu hình trước `exchange()` và lỗi khởi tạo CEF sau `exchange()` có hành vi thử lại khác nhau. [Thứ tự kiểm tra và khởi tạo](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L42)

```mermaid
sequenceDiagram
    participant Qt as Qt main() / MainWindow
    participant API as Public C API
    participant R as CefRuntime
    participant App as RuntimeApp
    participant CEF
    participant B as BrowserManager

    Qt->>API: sb_runtime_initialize_x11(config)
    API->>R: initialize(mode = X11Child)
    R->>R: Kiểm tra môi trường và exchange(true)
    R->>CEF: CefInitialize(settings, app)
    CEF->>App: OnBeforeCommandLineProcessing()
    CEF->>App: GetBrowserProcessHandler()
    CEF-->>R: Kết quả khởi tạo
    R-->>Qt: SB_OK qua C API nếu thành công
    loop Qt poll cho đến khi ready
        Qt->>API: sb_runtime_poll(&isReady)
        API->>R: poll(isReady)
        R->>R: getThreadStatus() và đặt m_isPumping
        R->>CEF: CefDoMessageLoopWork()
        opt Khi context sẵn sàng
            CEF->>App: OnContextInitialized()
        end
        R->>App: isReady()
        R-->>Qt: Cập nhật isReady qua C API
    end
    Qt->>API: sb_browser_create_child(parentXid, size, &browser)
    API->>R: Kiểm tra thread, isReady() và getMode()
    API->>B: createChild()
```

## 6. `browser_manager.cpp` — tạo cửa sổ và quản lý handle

Manager giữ một `std::unique_ptr<sb_browser>`. Wrapper `sb_browser` giữ `CefRefPtr<CefAdapter>`. Adapter nhận `CefBrowser` qua `OnAfterCreated()` và bỏ tham chiếu qua `OnBeforeClose()`. Client nhận con trỏ qua `sb_browser_t**`; SDK giữ ownership và chỉ giải phóng wrapper khi C API xác nhận đã đóng. [Ownership trong manager](../secure-browser-sdk/src/browser_manager/browser_manager.h#L6) · [Callback browser](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L68) · [Điều kiện release](../secure-browser-sdk/src/api/browser_api.cpp#L301)

### Hàm của `BrowserManager`

| Hàm | Logic và vấn đề giải quyết |
| --- | --- |
| `create()` | Chuẩn bị OSR bằng `CefWindowInfo::SetAsWindowless(kNullWindowHandle)` rồi chuyển cấu hình cho `createBrowser()`. [Đường OSR](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L52) |
| `createChild()` | Dùng `SetAsChild(parent, CefRect(...))` và đặt runtime style `ALLOY`, rồi gọi `createBrowser()`. Qt truyền X11 ID của `browserView` để Chromium hiển thị trực tiếp trong cửa sổ con. [Đường X11 child](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L59) · [Lấy XID từ Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L132) |
| `createBrowser()` | Gộp logic tạo browser của hai đường trên. Từ chối nếu `hasBrowser()` còn đúng. Tạo wrapper và adapter tạm, gọi `CreateBrowserSync()`, rồi chỉ lưu vào `m_browser` và ghi `*browser` khi thành công. Nếu CEF trả lỗi, wrapper tạm tự giải phóng theo scope. [Tạo browser dùng chung](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L70) |
| `resizeChild()` | Lấy X11 window handle từ `GetHost()->GetWindowHandle()` và display từ `cef_get_xdisplay()`. Nếu thiếu một trong hai thì trả `SB_ERROR_STATE`. Gọi `NotifyMoveOrResizeStarted()`, `XResizeWindow()` và `XFlush()` để gửi yêu cầu đổi kích thước cửa sổ con. [Resize X11](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L86) |
| `createWindow()` | Tạo `CefAdapter` và `CefBrowserView` với `BrowserViewDelegate`. Sau đó tạo cửa sổ độc lập qua `CefWindow::CreateTopLevelWindow()` và `BrowserWindowDelegate`. Hàm chỉ lưu wrapper và ghi handle đầu ra khi các bước tạo view và window thành công. [Cửa sổ độc lập](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L97) |
| `owns()` | Kiểm tra con trỏ khác null và bằng browser handle manager đang giữ. `getBrowserStatus()` dùng hàm này để loại handle ngoài instance. [Kiểm tra ownership](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L113) · [Kiểm tra trong C API](../secure-browser-sdk/src/api/browser_api.cpp#L20) |
| `hasBrowser()` | Kiểm tra manager còn giữ wrapper. Dùng để giới hạn một browser mỗi instance và chặn shutdown runtime trước khi release. [Kiểm tra browser hiện hành](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L117) · [Điều kiện shutdown](../secure-browser-sdk/src/api/browser_api.cpp#L97) |
| `release()` | Gọi `m_browser.reset()` để giải phóng wrapper và nhả tham chiếu adapter. `sb_browser_release()` gọi hàm này sau khi `CefAdapter::isClosed()` xác nhận browser đã đóng. [Giải phóng wrapper](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L121) · [Public API release](../secure-browser-sdk/src/api/browser_api.cpp#L301) |

### Delegate cho cửa sổ riêng

| Hàm | Logic và vấn đề giải quyết |
| --- | --- |
| `BrowserViewDelegate::GetBrowserRuntimeStyle()` | Cung cấp `CEF_RUNTIME_STYLE_ALLOY` cho CEF khi tạo browser view. [View delegate](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L10) |
| `BrowserWindowDelegate::BrowserWindowDelegate(view, size)` | Nhận và giữ view bằng `CefRefPtr`, lưu kích thước cho cửa sổ. [Constructor delegate](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L18) |
| `BrowserWindowDelegate::OnWindowCreated()` | Đặt tiêu đề, gắn view con, căn cửa sổ theo kích thước đã lưu, hiển thị rồi chuyển focus vào browser view. [Callback tạo cửa sổ](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L23) |
| `BrowserWindowDelegate::OnWindowDestroyed()` | Xóa tham chiếu `m_view` khi CEF báo cửa sổ đã bị hủy. [Callback hủy cửa sổ](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L31) |
| `BrowserWindowDelegate::CanClose()` | Cho phép đóng nếu view hoặc browser đã trống. Nếu browser còn sống, trả kết quả `GetHost()->TryCloseBrowser()` để CEF điều phối quá trình đóng. [Callback kiểm tra đóng](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L33) |
| `BrowserWindowDelegate::GetPreferredSize()` | Trả `m_size` cho CEF khi hỏi kích thước mong muốn. [Kích thước](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L41) |
| `BrowserWindowDelegate::GetWindowRuntimeStyle()` | Cung cấp `CEF_RUNTIME_STYLE_ALLOY` cho cửa sổ chứa view. [Window runtime style](../secure-browser-sdk/src/browser_manager/browser_manager.cpp#L42) |

```mermaid
flowchart TB
    Runtime["CefRuntime ready và mode hợp lệ"] --> OSR["sb_browser_create()"]
    Runtime --> X11["sb_browser_create_child()"]
    Runtime --> Win["sb_browser_create_window()"]
    OSR --> Create["create() / SetAsWindowless()"]
    X11 --> Child["createChild() / SetAsChild()"]
    Create --> Common["createBrowser()"]
    Child --> Common
    Common --> Sync["CefBrowserHost::CreateBrowserSync()"]
    Win --> NewWindow["createWindow()"]
    NewWindow --> Views["CefBrowserView + CefWindow + delegates"]
    Sync --> Handle["Giữ wrapper trong m_browser và trả sb_browser_t"]
    Views --> Handle
    Handle --> Resize["resizeChild() khi X11 child đổi kích thước"]
    Handle --> Close["sb_browser_close() và chờ OnBeforeClose()"]
    Close --> Release["sb_browser_release() gọi release()"]
    Release --> Shutdown["sb_runtime_shutdown() gọi CefShutdown()"]
```

```mermaid
sequenceDiagram
    participant Qt as Qt MainWindow
    participant API as Public C API
    participant B as BrowserManager
    participant A as CefAdapter
    participant C as CEF
    participant R as CefRuntime

    Qt->>API: sb_browser_close()
    API->>B: owns(browser)
    API->>A: close()
    A->>C: CloseBrowser(true)
    loop Qt tiếp tục poll khi đóng
        Qt->>API: sb_runtime_poll()
        API->>R: poll()
        R->>C: CefDoMessageLoopWork()
        opt CEF xác nhận đóng
            C->>A: OnBeforeClose()
        end
        Qt->>API: sb_browser_is_closed()
        API->>A: isClosed()
    end
    Qt->>API: sb_browser_release()
    API->>B: release()
    Qt->>API: sb_runtime_shutdown()
    API->>B: hasBrowser()
    API->>R: shutdown()
    R->>C: CefShutdown()
    Qt->>API: sb_sdk_destroy() sau khi event loop kết thúc
```

## 7. Tình trạng source browser khi đối chiếu

Ở commit `54abf33`, `CefAdapter::OnPaint()` còn khai báo `override` nhưng thiếu định nghĩa. Đây là callback OSR và có mặt trong bảng hàm ảo của adapter dùng chung, nên lỗi ảnh hưởng đến cả client Qt dùng X11. Sau khi khôi phục định nghĩa và build, cài lại SDK, Qt và ví dụ C đã link thành công. Kiểm tra callback trực tiếp cũng xác nhận frame view, popup và vị trí popup. [Định nghĩa `OnPaint()`](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L106) · [Kết quả kiểm tra hiện tại](task_status.md)
