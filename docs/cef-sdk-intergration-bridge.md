# Kết nối CEF với Secure Browser SDK qua C API

Chromium tạo request khi tải trang hoặc tài nguyên. Bridge phía App lấy dữ liệu từ callback CEF, chuyển thành đầu vào C API và áp dụng kết quả SDK trả về. Bản tích hợp này bật AdBlock khi khởi tạo và nạp rule trước khi tạo browser.

## 1. Build và liên kết SDK

```bash
./scripts/build.sh all
ctest --test-dir build/sdk --output-on-failure
```

1. Script build và install SDK vào `build/sdk-install/`. Package CMake xuất hai target `SecureBrowser::static` và `SecureBrowser::shared`.
2. Khi build App độc lập, script đưa thư mục cài SDK vào phạm vi tìm kiếm của CMake qua `SecureBrowser_ROOT`. App gọi `find_package(SecureBrowser 1 CONFIG REQUIRED)` và liên kết `SecureBrowser::static`. App dùng đúng header public từ package, còn executable mang sẵn mã SDK tĩnh.
3. App tiếp tục dùng `libcef.so` và tài nguyên CEF cạnh executable. `configure_file(... COPYONLY)` đặt bộ rule mặc định tại `build/app/bin/adblock.rules`.

Lệnh `./scripts/build.sh app` dùng lại SDK ở `build/sdk-install/`. Nếu package cục bộ còn thiếu, script tự build và cài SDK trước khi cấu hình App. Trong lần cấu hình đầu tiên, dùng `SecureBrowser_ROOT=/duong-dan/install ./scripts/build.sh app` để chọn SDK ở vị trí khác. Với thư mục build đã cấu hình, có thể đổi `SecureBrowser_DIR` trong CMake cache tới thư mục chứa `SecureBrowserConfig.cmake`. Nếu cấu hình trực tiếp bằng CMake hoặc Qt Creator, đặt `CMAKE_PREFIX_PATH` và `CEF_ROOT` theo đường dẫn đã cài. [Script build](../scripts/build.sh) · [CMake App](../secure-browser-app/CMakeLists.txt) · [CMake SDK](../secure-browser-sdk/CMakeLists.txt)

## 2. Tạo SDK session trước khi chạy CEF

1. Tiến trình chính đi vào `runBrowser()` sau `CefExecuteProcess()`. App đọc `--url` và `--rules`, kiểm tra môi trường X11 rồi tạo một `sdk::Session`.
2. `Session` gọi `sb_sdk_create(nullptr, &handle)`. `nullptr` chọn cấu hình mặc định của SDK với AdBlock bật. Session sở hữu `sb_sdk_t*` qua `std::unique_ptr` và custom deleter gọi `sb_sdk_destroy()`.
3. `sdk::AdBlock::loadRules()` chuyển đường dẫn tới `sb_adblock_load_rules()`. Đường dẫn mặc định lấy từ thư mục executable. `--rules` chọn file khác. Nếu nạp thất bại, App in lỗi rồi thoát với mã `2`. Lỗi cú pháp có số dòng bắt đầu từ `1`.
4. App gọi `CefInitialize()` rồi truyền adapter AdBlock theo tham chiếu cho `BrowserSession`. Session browser tạo `BrowserClient`. Khi đóng App, Qt chờ `OnBeforeClose()`, sau đó dừng vòng lặp. `runBrowser()` gọi `CefShutdown()` trước khi `sdk::Session` ra khỏi scope, để callback tài nguyên đang hoạt động vẫn có handle hợp lệ.

[main.cpp](../secure-browser-app/ui/main.cpp) · [SDK session](../secure-browser-app/cef/sdk/session.cpp) · [BrowserSession](../secure-browser-app/cef/browser/browser_session.cpp) · [Hợp đồng vòng đời C API](../secure-browser-sdk/include/secure_browser/secure_browser.h)

```plantuml
@startuml
title Vòng đời SDK khi App chạy cùng CEF
participant "runBrowser()" as App
participant "sdk::Session" as Session
participant "sdk::AdBlock" as AdBlock
participant "Public C API" as API
participant "CEF" as CEF

App -> Session : Tạo session
Session -> API : sb_sdk_create(nullptr, &handle)
API --> Session : SB_OK và handle mặc định
App -> AdBlock : loadRules(ruleFile)
AdBlock -> API : sb_adblock_load_rules(handle, path, &lineError)
alt Nạp rule thành công
    App -> CEF : CefInitialize()
    App -> App : Tạo BrowserSession và BrowserClient dùng adapter
    App -> CEF : Tạo browser và xử lý request
    App -> CEF : CloseBrowser() qua BrowserSession
    CEF --> App : OnBeforeClose() qua BrowserClient
    App -> CEF : CefShutdown() sau khi vòng lặp Qt kết thúc
else Nạp rule thất bại
    App -> App : In lỗi và chuẩn bị trả mã 2
end
App -> Session : Session ra khỏi scope
Session -> API : sb_sdk_destroy(handle)
@enduml
```

## 3. Nối callback request đến C API

| File | Trách nhiệm |
|---|---|
| [`cef/client/browser_client.cpp`](../secure-browser-app/cef/client/browser_client.cpp) | `GetRequestHandler()` đăng ký `BrowserClient` với CEF. `GetResourceRequestHandler()` tạo `RequestBridge` và truyền initiator CEF cung cấp. |
| [`cef/integration/cef_request_adapter.cpp`](../secure-browser-app/cef/integration/cef_request_adapter.cpp) | `OnBeforeResourceLoad()` đọc URL, ánh xạ loại tài nguyên từ CEF và gọi adapter. `GetResourceHandler()` cung cấp trang chặn nội bộ khi cần. |
| [`cef/sdk/adblock/adblock.cpp`](../secure-browser-app/cef/sdk/adblock/adblock.cpp) | Tạo `sb_request_t`, gọi `sb_adblock_check_request()` và trả quyết định cho bridge. |
| [`src/api/adblock_api.cpp`](../secure-browser-sdk/src/api/adblock_api.cpp) | Kiểm tra tham số C, gọi engine từ handle và chuyển lỗi C++ thành status của SDK. |

`sb_request_t` mang URL đích, initiator tùy chọn và `sb_resource_type_t`. `RequestBridge` giữ initiator cho vòng đời handler và giữ chuỗi URL cho tới khi C API trả về. Engine hiện xét rule theo URL đích. Callback xử lý tài nguyên chạy trên luồng I/O của CEF. Rule đã được parse khi khởi động và mỗi lần kiểm tra đọc snapshot từ SDK. [AdBlock C API](../secure-browser-sdk/include/secure_browser/adblock.h) · [CEF resource callbacks](https://cef-builds.spotifycdn.com/docs/154.0/classCefResourceRequestHandler.html)

| Kết quả SDK | Bridge áp dụng vào CEF |
|---|---|
| `SB_OK` và `ALLOW` | `RV_CONTINUE` cho tải bình thường. |
| `SB_OK` và `BLOCK` tài nguyên con hoặc iframe | `RV_CANCEL` hủy tải. |
| `SB_OK` và `BLOCK` tài liệu chính | `RV_CONTINUE` tới bước `GetResourceHandler()`. Handler trả trang HTML nội bộ với mã HTTP `403`. |
| C API trả lỗi | Tiếp tục tải với `RV_CONTINUE`. |

Log request gắn với browser chỉ in hostname và `ALLOWED` hoặc `BLOCKED`. Cùng một hostname có thể xuất hiện với cả hai trạng thái nếu có dòng `allow-url` cho một URL cụ thể.

```plantuml
@startuml
title Từ callback CEF đến quyết định AdBlock
participant "CEF / Chromium" as CEF
participant BrowserClient as Client
participant RequestBridge as Bridge
participant "sdk::AdBlock" as Adapter
participant "Public C API" as API
participant AdBlockEngine as Engine

CEF -> Client : GetResourceRequestHandler(..., initiator, ...)
Client --> CEF : RequestBridge
CEF -> Bridge : OnBeforeResourceLoad(request)
Bridge -> Adapter : isRequestBlocked(url, initiator, resourceType)
Adapter -> API : sb_adblock_check_request(handle, &request, &decision)
API -> Engine : checkRequest(request)
Engine --> API : ALLOW hoặc BLOCK
API --> Adapter : status và decision
Adapter --> Bridge : true khi SB_OK và BLOCK
alt Cho phép hoặc lỗi SDK
    Bridge --> CEF : RV_CONTINUE
else Chặn tài nguyên con hoặc iframe
    Bridge --> CEF : RV_CANCEL
else Chặn tài liệu chính
    Bridge --> CEF : RV_CONTINUE
    CEF -> Bridge : GetResourceHandler()
    Bridge --> CEF : Trang chặn 403 nội bộ
end
@enduml
```

## 4. Kiểm tra bằng HTTP loopback

Bộ rule mẫu chặn host `127.0.0.2` và cho phép đúng URL `http://127.0.0.2:8765/essential.js`. Có thể dựng trang kiểm tra bằng Node.js ở terminal riêng. Đoạn này dùng hai địa chỉ loopback và chỉ cần Node.js khi thử demo.

```bash
node <<'JS'
const http = require('node:http');
const port = 8765;

for (const host of ['127.0.0.1', '127.0.0.2']) {
    http.createServer((request, response) => {
        console.log(host, request.url);
        if (request.url === '/essential.js' || request.url === '/ad.js') {
            const id = request.url === '/essential.js' ? 'essential' : 'ad';
            response.writeHead(200, {'Content-Type': 'application/javascript'});
            response.end(`document.getElementById('${id}').textContent = '${id} đã chạy';`);
            return;
        }
        response.writeHead(200, {'Content-Type': 'text/html; charset=utf-8'});
        response.end(`<!doctype html>
<p id="essential">Đang chờ essential.js</p>
<p id="ad">ad.js chưa chạy</p>
<script src="http://127.0.0.2:${port}/essential.js"></script>
<script src="http://127.0.0.2:${port}/ad.js"></script>`);
    }).listen(port, host, () => console.log(`Listening on http://${host}:${port}/`));
}
JS
```

Trong terminal chạy App, mở trang điều khiển trên `127.0.0.1`.

```bash
./build/app/bin/secure_browser_demo --url http://127.0.0.1:8765/
```

- Dòng `essential đã chạy` xuất hiện, còn `ad.js chưa chạy` giữ nguyên. Log server có `/essential.js`. Log App có `127.0.0.2 ALLOWED` và `127.0.0.2 BLOCKED`.
- Nhập `http://127.0.0.2:8765/` vào thanh địa chỉ. App hiển thị `Page blocked by AdBlock` từ phản hồi nội bộ. Server giữ nguyên số lần nhận request tài liệu chính trên `127.0.0.2`.
- Dùng `--rules /duong-dan/rules.txt` để thay bộ rule. Một file chỉ chứa dòng comment bắt đầu bằng `#` cho phép cả hai script trong bài thử.

Smoke test trên Xvfb đã xác nhận request bị chặn không đến server, ngoại lệ URL vẫn tải và trang chặn nội bộ hiển thị khi mở tài liệu chính. App cũng đã được kiểm tra với file rule thay thế, file thiếu và lỗi cú pháp ở dòng 2.
