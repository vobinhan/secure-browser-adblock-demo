# Phát triển và phát hành Secure Browser SDK

> Tài liệu lưu lại thiết kế và kiểm thử của SDK 1.x. SDK 2.0 đã gỡ AdBlock. Dùng [hướng dẫn build hiện tại](build-commands.md) và [bối cảnh dự án](../PROJECT_CONTEXT.md) khi làm việc với source hiện tại. [Mã nguồn SDK 1.x](https://github.com/vobinhan/secure-browser-adblock-demo/tree/54abf3320c8d6c0e0a1c55f82868f7b98f462d00).

Tài liệu này ghi nhận các quyết định kỹ thuật của SDK 1.1.0 và cách kiểm tra chúng khi thay đổi hoặc phát hành thư viện. SDK cung cấp C API cho AdBlock và browser dùng CEF. Qt client là một ứng dụng tiêu thụ SDK thông qua CMake package. [Kiến trúc dự án](../req.md) · [Luồng Qt client và SDK](qt-client-sdk-flow.md)

## 1. Phạm vi hỗ trợ và phân chia trách nhiệm

| Thành phần | Trách nhiệm trong repo hiện tại |
| --- | --- |
| Public C API | Khai báo handle, kiểu dữ liệu, hàm và mã lỗi. Client chỉ cần các header trong `include/secure_browser/`. |
| SDK instance | Quản lý quyền sở hữu `SecurityManager`, `CefRuntime` và `BrowserManager`. Hai thành phần CEF chỉ có trong bản browser. |
| AdBlock | Nạp rule, so khớp URL đích, lưu trạng thái ON/OFF và đếm lần ra quyết định. Có thể build riêng bằng `SB_BUILD_BROWSER=OFF`. |
| Tích hợp CEF | Khởi tạo và dừng Chromium, tạo browser, nhận callback và ánh xạ quyết định AdBlock thành hành vi của CEF. Bản browser hiện hỗ trợ Linux x86_64. |
| Qt client | Quản lý giao diện, vùng nhúng X11, thao tác điều hướng và nơi lấy file rule. Client liên kết với thư viện SDK đã cài. |

[SDK instance](../secure-browser-sdk/src/sdk_core/sdk_instance.h) · [Cấu hình build CEF](../secure-browser-sdk/cmake/cef.cmake) · [CMake Qt client](../secure-browser-client-qt/CMakeLists.txt)

```mermaid
flowchart LR
    Qt["Qt client hoặc ứng dụng khác"] --> API["Public C API"]
    Files["File rule do client chọn"] --> API
    API --> SDK["sb_sdk"]
    SDK --> Runtime["CefRuntime và BrowserManager"]
    SDK --> Security["SecurityManager"]
    Runtime --> CEF["CEF / Chromium"]
    CEF --> Adapter["CefAdapter và request handler"]
    Adapter --> Security
    Security --> Engine["AdBlockEngine"]
    Engine --> Store["RuleStore và matcher"]
```

SDK dùng **Composition** để sở hữu các thành phần. **Adapter** xử lý callback tại ranh giới CEF. Các hàm `sb_*` là facade để ứng dụng gọi vào tầng triển khai. Khi thêm một tính năng, phần policy nên có module và bộ kiểm thử riêng. Chọn callback phù hợp với dữ liệu cần đánh giá, ví dụ `OnBeforePopup()` cho quyết định về popup. Hiện `SecurityManager` sở hữu một engine AdBlock, còn `OnBeforePopup()` chặn popup theo mô hình một browser view. [SecurityManager](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/security/security_manager.h) · [CEF Adapter](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp)

## 2. Public API, ABI và đa ngôn ngữ

Ba nhóm header public được chia theo trách nhiệm.

| Header | API và dữ liệu tiêu biểu |
| --- | --- |
| `secure_browser.h` | `sb_sdk_t`, `sb_sdk_create()`, `sb_sdk_destroy()`, `sb_sdk_version()` và `sb_status_t`. |
| `adblock.h` | Nạp rule, kiểm tra URL, bật/tắt AdBlock và đọc thống kê. |
| `browser.h` | Khởi tạo runtime, tạo browser, điều hướng, gửi sự kiện đầu vào và đóng browser. Header này được cài cùng bản SDK có browser. |

[Public headers](../secure-browser-sdk/include/secure_browser/) · [CMake cài header](../secure-browser-sdk/CMakeLists.txt)

- **Ranh giới C.** Header dùng `extern "C"` khi được include từ C++. Kết hợp với `SB_API`, các entry point có tên C và được export ra shared library. Cấu trúc nội bộ của `sb_sdk_t` và `sb_browser_t` do SDK quản lý. [Public header cơ sở](../secure-browser-sdk/include/secure_browser/secure_browser.h)
- **Tương thích nhị phân.** Khi phát triển tiếp, giữ chữ ký, layout struct, giá trị enum và quy tắc ownership của API đã phát hành cùng major. Chẳng hạn, đổi thứ tự trường trong `sb_request_t` có thể làm binary đã build đọc sai dữ liệu. Khi cần thêm dữ liệu, cân nhắc hàm mới hoặc một kiểu cấu hình có version. Version CMake hiện là `1.1.0`, `sb_sdk_version()` lấy version khi build và SONAME Linux là `libsecure_browser.so.1`. [CMake SDK](../secure-browser-sdk/CMakeLists.txt) · [Cài đặt C API](../secure-browser-sdk/src/api/sdk_api.cpp)
- **Gọi từ ngôn ngữ khác.** C/C++ có ví dụ build được và Python đã được dùng để kiểm thử API policy qua `ctypes`. Với Rust, Go hoặc C#, cần khai báo đúng C ABI, kích thước kiểu dữ liệu, callback và vòng đời con trỏ. Bản SDK có CEF dùng cùng constraints của CEF trên hệ điều hành đích. [Ví dụ C](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/examples/bundled_client/) · [Hợp đồng callback browser](../secure-browser-sdk/include/secure_browser/browser.h)

### Ý nghĩa từng mã `sb_status_t`

`sb_status_t` báo lời gọi C API thành công hay thất bại. Client kiểm tra mã trả về trước khi sử dụng dữ liệu đầu ra. Giá trị số được khai báo rõ trong public header để giữ hợp đồng với client đã build hoặc đã khai báo mã lỗi qua FFI. [Định nghĩa enum](../secure-browser-sdk/include/secure_browser/secure_browser.h#L21)

| Giá trị | Khi nào SDK trả mã này | Cách client xử lý |
| --- | --- | --- |
| `SB_OK` (`0`) | Lời gọi hoàn thành thành công. Ví dụ, `sb_adblock_load_rules()` đã công bố bộ rule mới. Với `sb_runtime_poll()`, lượt poll thành công và `isReady` cho biết CEF đã sẵn sàng hay chưa. | Đọc kết quả đầu ra tương ứng. Với CEF, đợi `isReady != 0` rồi mới tạo browser. [Nạp rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L4) · [Poll CEF](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L86) |
| `SB_ERROR_ARGUMENT` (`1`) | Đối số thiếu hoặc không hợp lệ. Ví dụ, `sb_sdk_create()` nhận con trỏ đầu ra `NULL`, `sb_adblock_load_rules()` nhận đường dẫn rỗng hoặc `sb_browser_create_child()` nhận parent XID bằng `0`. | Sửa tham số truyền vào. Nếu C API yêu cầu con trỏ đầu ra, truyền địa chỉ của biến nhận kết quả. [Tạo SDK](../secure-browser-sdk/src/api/sdk_api.cpp#L6) · [Nạp rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L4) · [Tạo browser con](../secure-browser-sdk/src/api/browser_api.cpp#L140) |
| `SB_ERROR_IO` (`2`) | SDK không mở hoặc không đọc hết được file rule. Khi khởi tạo CEF, mã này cũng xuất hiện nếu thiếu `DISPLAY` trong chế độ X11 hoặc đường dẫn runtime không đáp ứng yêu cầu, chẳng hạn subprocess thiếu quyền thực thi. | Kiểm tra file, quyền truy cập và cấu hình môi trường tương ứng với hàm gọi. [Đọc file rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp#L69) · [Kiểm tra môi trường CEF](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L49) |
| `SB_ERROR_RULE` (`3`) | Parser gặp dòng rule sai cú pháp hoặc giá trị không hợp lệ. Ví dụ, `block-domain` thiếu domain. SDK ghi số dòng lỗi đầu tiên, tính từ `1`, nếu client truyền `line_error`. Bộ rule đang dùng vẫn được giữ. | Sửa dòng được báo rồi nạp lại file. `line_error` được đặt về `0` khi bắt đầu lời gọi và chỉ nhận số dòng khi parser phát hiện rule lỗi. [C API nạp rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L4) · [Parser](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp#L75) · [Cập nhật bộ rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L4) |
| `SB_ERROR_INTERNAL` (`4`) | Lỗi trong lúc thực thi. Ví dụ, SDK bắt được exception C++ khi tạo instance hoặc đánh giá request, hay `CefInitialize()` trả `false`. | Ghi tên hàm, mã lỗi và ngữ cảnh gọi để chẩn đoán. Khi khởi tạo CEF thất bại, đối chiếu thêm log của Chromium. [Tạo SDK](../secure-browser-sdk/src/api/sdk_api.cpp#L6) · [Đánh giá request](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L22) · [Khởi tạo CEF](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L69) |
| `SB_ERROR_STATE` (`5`) | Trạng thái hiện tại chưa cho phép thao tác. Ví dụ, tạo browser trước khi runtime ready, gọi API tạo browser sai chế độ, hoặc gọi `sb_runtime_shutdown()` khi browser handle chưa được release. | Kiểm tra thứ tự initialize → poll ready → tạo browser và close → chờ browser đóng → release → shutdown. Dùng hàm tạo browser tương ứng với chế độ đã khởi tạo. [Điều kiện tạo browser](../secure-browser-sdk/src/api/browser_api.cpp#L140) · [Điều kiện shutdown](../secure-browser-sdk/src/api/browser_api.cpp#L94) |
| `SB_ERROR_THREAD` (`6`) | Một API runtime hoặc browser kiểm tra thấy lời gọi đến từ thread khác với thread đã khởi tạo CEF. Ví dụ, worker thread gọi `sb_runtime_poll()` trong khi CEF được khởi tạo trên thread UI. | Chuyển thao tác về thread đã khởi tạo CEF. Qt client dùng timer trên thread UI để poll. [Kiểm tra thread](../secure-browser-sdk/src/cef_runtime/runtime.cpp#L80) · [Poll trong Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L104) |

Với AdBlock, `sb_adblock_check_request()` có thể trả `SB_OK` và ghi `SB_DECISION_BLOCK` vào `decision`. Khi đó lời gọi đã thành công và policy quyết định chặn request. Hàm đặt mặc định đầu ra thành `SB_DECISION_ALLOW` trước khi kiểm tra đủ tham số, nên client chỉ sử dụng `decision` sau khi đã nhận `SB_OK`. [C API kiểm tra request](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L22)

## 3. Quyền sở hữu handle và luồng thực thi

| Đối tượng hoặc lời gọi | Hợp đồng cần giữ |
| --- | --- |
| `sb_sdk_create(config, &handle)` | SDK ghi handle qua tham số con trỏ cấp hai. Caller sở hữu handle và gọi `sb_sdk_destroy()` đúng lúc. Qt dùng `unique_ptr` với deleter `sb_sdk_destroy`. |
| Browser handle | SDK sở hữu object nội bộ. Client gọi close, chờ xác nhận rồi gọi release. Sau release, con trỏ browser của caller hết hiệu lực. |
| Runtime và browser API | Chạy trên thread đã khởi tạo CEF, thường là main/UI thread. SDK giới hạn một lần khởi tạo CEF trong một tiến trình. |
| AdBlock API | Có thể nạp rule, kiểm tra request, bật/tắt và đọc bộ đếm đồng thời trên handle còn sống. Caller dừng và chờ các luồng gọi SDK trước khi hủy handle. |
| Chuỗi C và callback OSR | Chuỗi API AdBlock được mượn trong thời gian gọi. Pixel buffer OSR được mượn đến khi callback trả về. Host sao chép buffer nếu cần giữ lại và giữ `user_data` hợp lệ đến khi browser đóng. |

[Public API](../secure-browser-sdk/include/secure_browser/secure_browser.h) · [Browser API](../secure-browser-sdk/include/secure_browser/browser.h) · [Vòng đời CEF](../secure-browser-sdk/src/cef_runtime/runtime.cpp)

Qt duy trì một timer gọi `sb_runtime_poll()`. Ở dưới, SDK gọi `CefDoMessageLoopWork()`. Khi nhận `OnContextInitialized()`, SDK báo runtime sẵn sàng để host tạo browser. Sau khi yêu cầu đóng, timer vẫn chạy đến khi CEF xác nhận đóng browser. `sb_sdk_destroy()` chỉ xóa instance khi runtime đã dừng. [Message loop của CEF](https://github.com/chromiumembedded/cef/blob/master/docs/general_usage.md#message-loop-integration) · [Luồng đóng phía Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L152)

```mermaid
sequenceDiagram
    participant Host as Host
    participant API as SDK C API
    participant CEF
    Host->>API: sb_sdk_create()
    Host->>API: sb_adblock_load_rules()
    Host->>API: sb_runtime_initialize_x11()
    API->>CEF: CefInitialize()
    loop Host poll tới khi ready
        Host->>API: sb_runtime_poll()
        API->>CEF: CefDoMessageLoopWork()
    end
    Host->>API: sb_browser_create_child()
    API->>CEF: CreateBrowserSync() với parent XID
    Host->>API: sb_browser_close()
    loop Host tiếp tục poll
        Host->>API: sb_runtime_poll() và sb_browser_is_closed()
    end
    Host->>API: sb_browser_release()
    Host->>API: sb_runtime_shutdown()
    API->>CEF: CefShutdown()
    Host->>API: sb_sdk_destroy()
```

SDK có ba chế độ browser. Qt client đang dùng **X11 child**, truyền `browserView->winId()` vào `sb_browser_create_child()` và giữ parent widget sống đến khi browser đã đóng. **Windowed** tạo cửa sổ Chromium riêng. **OSR** trả frame BGRA về callback để host tự vẽ và gửi sự kiện đầu vào. [Các chế độ browser](../secure-browser-sdk/CLIENT_GUIDE.md)

Khi rà code ít thấy chỗ gọi trực tiếp, kiểm tra cả điểm vào từ CEF và các C API dành cho client khác. Trong OSR, `GetRenderHandler()` trả adapter cho CEF. CEF gọi `OnPaint()` rồi adapter chuyển frame và `m_userData` tới callback `on_frame` của host. Đường X11 child dùng cửa sổ native để hiển thị. Các trường `source_url` và `resource_type` trong `sb_request_t` được giữ trong layout C API cho rule theo ngữ cảnh sau này. [Khai báo handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.h) · [Chuyển frame](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L103) · [Struct request](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/include/secure_browser/adblock.h#L16)

## 4. Chính sách AdBlock, dữ liệu rule và hiệu năng

Mỗi SDK instance giữ một bộ rule đang hoạt động. `sb_adblock_load_rules()` và `sb_adblock_load_custom_rules()` dùng cùng parser. Một lần nạp thành công thay bộ đang hoạt động. Parser kiểm tra hết file trước khi công bố snapshot bất biến. Request đang chạy giữ snapshot đã lấy, còn lần nạp lỗi để bộ đang hoạt động tiếp tục phục vụ. Matcher dùng hash set cho domain và URL chính xác, đồng thời tìm kiếm nhị phân cho tiền tố URL đã được sắp xếp lúc nạp. [AdBlockEngine](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp) · [Parser](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp) · [Matcher](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp)

| Quyết định cần nhớ | Hành vi hiện tại |
| --- | --- |
| Thứ tự rule | Ưu tiên `allow-url`, rồi `allow-domain`, `block-domain`, `block-url-prefix` và cho phép mặc định. Rule domain khớp hostname và subdomain theo ranh giới dấu chấm. |
| Request bị chặn | CEF hủy tài nguyên phụ. Nếu là tài liệu chính, SDK cấp phản hồi HTML `403` nội bộ để Chromium hiển thị trang chặn. |
| Lỗi callback | Lỗi trước khi xác định chặn đi theo đường tải bình thường. Nếu quyết định đã là chặn và SDK không tạo được trang chặn, handler hủy request. |
| Khi AdBlock tắt | Engine bỏ qua matcher, cho phép request và vẫn tăng `allowed`. |
| Ý nghĩa bộ đếm | `blocked` và `allowed` đếm lượt đánh giá trong vòng đời SDK, gồm cả lời gọi C API trực tiếp. Hai giá trị được đọc độc lập và UI đọc lại định kỳ. |

[Luồng AdBlock](adblock.md) · [CEF áp dụng quyết định](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp) · [Cập nhật status bar](../secure-browser-client-qt/ui/mainwindow.cpp#L145)

Qt client dùng `easylist.rules` sinh cạnh executable khi build. CMake nhập tập con rule domain của EasyList và kết hợp các host quảng cáo cục bộ từ `default-adblock.rules`. Client truyền đúng một file vào SDK khi khởi động. Các quy tắc theo loại tài nguyên, site nguồn, wildcard và ẩn phần tử HTML nằm ngoài phần nhập hiện tại. Khi kiểm tra website thật, lấy host hay đường dẫn quảng cáo từ request thực tế. Ví dụ, ở VnExpress, bộ bổ sung chặn host phục vụ eClick và vẫn cho phép trang chính cùng CDN nội dung. [Bộ rule mặc định](../secure-browser-client-qt/rules/default-adblock.rules) · [Bộ nhập EasyList](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-client-qt/cmake/ImportEasyList.cmake)

## 5. Build, export và phân phối thư viện

| Vấn đề | Cách triển khai hiện tại |
| --- | --- |
| Biên dịch | `secure-browser-sdk/CMakeLists.txt` tạo cả target tĩnh và động từ cùng danh sách source. Bản AdBlock chạy với C++17, bản browser dùng CEF wrapper và C++20. |
| Public symbol | CMake đặt visibility mặc định là hidden. Macro `SB_API` cùng định nghĩa `SB_EXPORTS` đưa các hàm C cần dùng ra shared library. |
| Thư viện tĩnh | `libsecure_browser_static.a` được link vào ứng dụng bằng `SecureBrowser::static`. Với bản browser, app vẫn dùng `libcef.so` và các tài nguyên runtime của CEF. |
| Thư viện động | `libsecure_browser.so` được dùng qua `SecureBrowser::shared`. Giữ SONAME và link symlink hợp lệ trong bản cài đặt. |
| CMake package | `install(EXPORT ...)` công bố imported targets và `configure_package_config_file()` tạo `SecureBrowserConfig.cmake`. Client tìm gói qua `find_package(SecureBrowser CONFIG REQUIRED)` bằng prefix đã cài. |
| CEF kèm SDK | `SB_BUILD_BROWSER=ON` build browser. `SB_BUNDLE_CEF=ON` cài `libcef.so`, `secure_browser_subprocess`, sandbox helper, file tài nguyên và `locales/`. Package công bố `SecureBrowser::subprocess` và `SecureBrowser_RUNTIME_DIR`. |

[CMake SDK](../secure-browser-sdk/CMakeLists.txt) · [CMake package config](../secure-browser-sdk/cmake/SecureBrowserConfig.cmake.in) · [Hướng dẫn client](../secure-browser-sdk/CLIENT_GUIDE.md)

Quy trình trong repo là chạy `./scripts/rebuild-sdk.sh` để clean và build, sau đó chạy `./scripts/install-sdk.sh` để cài bản browser kèm CEF vào `stage/`. Client build độc lập từ bản cài đặt. Với gói bundled, SDK và subprocess dùng RPATH tương đối để tìm CEF. Package browser đưa CEF vào dependencies của executable khi link. Khi tích hợp theo kiểu nạp thư viện sau lúc host đã khởi động, cần kiểm tra thứ tự nạp thư viện với yêu cầu Linux của Chromium. [Lệnh build, install và đóng gói](build-commands.md) · [Phụ thuộc khi link](../secure-browser-sdk/README.md)

Khi phân phối cho người dùng, có thể tạo archive SDK kèm CEF, checksum SHA-256 và hướng dẫn tích hợp từ một prefix đóng gói riêng. Giữ cấu trúc `include/`, `lib/`, `bin/` và các notice đi kèm. Với dự án dùng GitHub, archive có thể được đính kèm vào Release cùng tag tương ứng. Máy nhận gói vẫn cần các thư viện hệ thống do bản CEF và bộ công cụ build sử dụng. [Tạo archive từ bản build](build-commands.md#6-tạo-archive-sdk-kèm-cef) · [CEF binary distribution](https://github.com/chromiumembedded/cef/blob/master/docs/general_usage.md#using-a-binary-distribution)

### Ví dụ client C độc lập

Ví dụ này kiểm tra một URL trong bộ rule mẫu của repo. Lưu chương trình thành `main.c`.

```c
#include <secure_browser/adblock.h>
#include <inttypes.h>
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: check_adblock <rules-file>\n");
        return 2;
    }

    sb_sdk_t *sdk = NULL;
    sb_status_t status = sb_sdk_create(NULL, &sdk);
    if (status != SB_OK) {
        fprintf(stderr, "Could not create SDK (%d)\n", status);
        return 1;
    }

    uint64_t line_error = 0;
    status = sb_adblock_load_rules(sdk, argv[1], &line_error);
    if (status != SB_OK) {
        fprintf(stderr, "Could not load rules (%d, line %" PRIu64 ")\n", status, line_error);
        sb_sdk_destroy(sdk);
        return 2;
    }

    const sb_request_t request = { .url = "https://ads.example.test/" };
    sb_decision_t decision;
    status = sb_adblock_check_request(sdk, &request, &decision);
    if (status == SB_OK) {
        if (decision == SB_DECISION_BLOCK) {
            puts("BLOCK");
        } else {
            puts("ALLOW");
        }
    }
    sb_sdk_destroy(sdk);
    if (status != SB_OK) {
        return 1;
    }
    return 0;
}
```

Đặt file `CMakeLists.txt` cạnh `main.c`.

```cmake
cmake_minimum_required(VERSION 3.24)
project(CheckAdBlock LANGUAGES C CXX)

find_package(SecureBrowser 1.1 CONFIG REQUIRED)
add_executable(check_adblock main.c)
target_compile_features(check_adblock PRIVATE c_std_11)
target_link_libraries(check_adblock PRIVATE SecureBrowser::shared)
```

Từ thư mục client chứa hai file trên, đặt `repo_root` thành đường dẫn repo SDK.

```bash
repo_root=/duong-dan/toi/secure-browser-demo
sdk_prefix="$repo_root/stage/secure-browser-sdk-browser-1.1.0-linux-x86_64"

cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$sdk_prefix"
cmake --build build
./build/check_adblock "$repo_root/secure-browser-client-qt/rules/adblock.rules"
```

Với rule mẫu hiện tại, kết quả là `BLOCK`. Ví dụ này chỉ gọi policy API, nên trình tự khởi tạo và shutdown CEF dành cho các ứng dụng tạo browser. [Ví dụ C tạo browser](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/examples/bundled_client/main.c)

## 6. Các vấn đề vận hành cần kiểm tra

- **Sandbox và nguồn runtime.** Giữ sandbox của Chromium khi tích hợp. Trên Linux, kiểm tra user namespace, AppArmor và cấu hình `chrome-sandbox` khi CEF báo lỗi khởi động. Dùng helper phù hợp với runtime và do hệ thống quản lý khi cần SUID. Bản archive chứa executable helper, còn việc thiết lập quyền phù hợp với máy đích thuộc bước triển khai. [Hướng dẫn sandbox của Chromium](https://chromium.googlesource.com/chromium/src/+/main/docs/security/apparmor-userns-restrictions.md) · [Xử lý lỗi trong Qt client](../secure-browser-client-qt/README.md#sửa-lỗi-the-suid-sandbox-helper-binary-was-found-but-is-not-configured-correctly)
- **Phiên bản phụ thuộc và tài nguyên.** Ghi lại bản SDK, CEF và hệ điều hành build. Khi cập nhật CEF, build lại wrapper cùng phiên bản và chạy lại kiểm thử browser, subprocess, sandbox, request callback và shutdown. Giữ tài nguyên CEF trong đúng bố cục khi di chuyển package. [Thiết lập CEF](../secure-browser-sdk/cmake/cef.cmake) · [Gói runtime](../secure-browser-sdk/CLIENT_GUIDE.md)
- **Dữ liệu rule từ bên ngoài.** Ghi nhận nguồn, phiên bản hoặc ngày lấy rule khi tạo bản phát hành có kèm dữ liệu. Công đoạn nhập EasyList của app có thể nhận file cục bộ qua `SB_EASYLIST_SOURCE` để tái hiện cùng bộ rule. Nếu phân phối file đã chuyển đổi, kiểm tra notice và điều khoản của bản rule tương ứng. [Lệnh build với rule cục bộ](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/docs/build-commands.md#4-tạo-hoặc-cập-nhật-easylist) · [Giấy phép EasyList](https://easylist.to/pages/licence.html)
- **Chẩn đoán lỗi.** Tách lỗi configure, link, startup runtime và lỗi rule. Khi Qt Creator báo `Could not find SecureBrowser`, kiểm tra `SecureBrowser_DIR`, version package và prefix đã cài. Khi app mở được nhưng quảng cáo còn hiển thị, đối chiếu request thật với bộ rule đang nạp và kiểm tra hành vi ON/OFF bằng log máy chủ. [CMake Qt client](../secure-browser-client-qt/CMakeLists.txt) · [Cách AdBlock ra quyết định](adblock.md)

## 7. Ma trận kiểm thử và bàn giao

| Nhóm kiểm tra | Kết quả cần kiểm tra khi thay đổi SDK |
| --- | --- |
| C API và ABI | Build client C với cả `SecureBrowser::static` và `SecureBrowser::shared`. Kiểm tra mã lỗi, tham số đầu ra, symbol public và hành vi client cũ trên phiên bản tương thích. |
| Rule và cạnh tranh | Thử thứ tự ngoại lệ, hostname và subdomain, tiền tố URL, file sai cú pháp, reload trong lúc nhiều request đang chạy, chuyển ON/OFF và kiểm tra bộ đếm. |
| Build và cài đặt | Configure SDK độc lập, tạo archive, giải nén vào prefix khác rồi build client qua `find_package()`. Kiểm tra shared loader bằng `ldd` và đọc danh sách symbol với `nm -D` trên Linux. |
| Chromium và Qt | Chạy browser với sandbox. Kiểm tra hiển thị, điều hướng, resize, bộ đếm, tải nhiều tài nguyên và shutdown theo thứ tự. Kiểm tra riêng từng chế độ browser nếu thay đổi API tương ứng. |
| Website thực tế | So sánh địa chỉ tài nguyên quan trọng và quảng cáo với rule. Dùng máy chủ cục bộ cho bài kiểm tra lặp lại vì nội dung và quảng cáo của website thật thay đổi. |

Các lượt kiểm tra trong workspace từng xác nhận build và link tĩnh/động, gọi policy từ C và Python, nạp rule khi có request đồng thời, chạy Qt/Chromium trên X11 và tải trang chủ VnExpress cùng YouTube. Phạm vi đã xác nhận là Linux x86_64. Phát video và triển khai trên hệ điều hành khác là các hạng mục kiểm thử riêng.

Hồ sơ bàn giao của một bản phát hành nên ghi rõ version SDK và CEF, nền tảng, cấu hình build, tên archive và checksum, các API thay đổi, ví dụ client, lệnh kiểm thử đã chạy cùng phần còn cần xác minh. Dùng [lệnh build](build-commands.md), [hướng dẫn cho client](../secure-browser-sdk/CLIENT_GUIDE.md) và [luồng Qt/CEF](qt-client-sdk-flow.md) làm tài liệu chi tiết đi kèm.
