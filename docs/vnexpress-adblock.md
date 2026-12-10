# AdBlock chặn gì khi mở VnExpress?

> Tài liệu lưu lại thiết kế và kiểm thử của SDK 1.x. SDK 2.0 đã gỡ AdBlock. Dùng [hướng dẫn build hiện tại](build-commands.md) và [bối cảnh dự án](../PROJECT_CONTEXT.md) khi làm việc với source hiện tại. [Mã nguồn SDK 1.x](https://github.com/vobinhan/secure-browser-adblock-demo/tree/54abf3320c8d6c0e0a1c55f82868f7b98f462d00).

Với bộ rule mặc định trong repo, SDK **cho qua trang chính `vnexpress.net`** và **chặn các request khớp rule**, ví dụ script eClick từ `s.eclick.vn` và Google Publisher Tag từ `securepubads.g.doubleclick.net`. SDK vẫn **cho qua `scdn.eclick.vn`**, dù bản kiểm tra công khai của VnExpress ghi nhận các script quảng cáo được phục vụ từ host này. [Rule mặc định trong repo](../secure-browser-client-qt/rules/default-adblock.rules) · [Tài nguyên được ghi nhận trên VnExpress](https://beavercheck.com/results/cd295a3f-dba9-42e7-b0b4-a3fad13fef21/content) · [Vai trò của Google Publisher Tag](https://developers.google.com/publisher-tag/guides/get-started)

## 1. Ứng dụng nạp bộ rule nào?

1. Khi build Qt client, CMake chạy `ImportEasyList.cmake` và ghi `secure-browser-client-qt/build/desktop/bin/easylist.rules` nếu dùng preset `desktop`. Cấu hình mặc định lấy 9 rule từ `default-adblock.rules` trong repo. Nếu chỉ định `SB_EASYLIST_SOURCE`, CMake nhập thêm rule từ file EasyList trên ổ đĩa. Bản khảo sát bên dưới từng dùng đầu ra có 46.634 dòng `block-domain`, gồm 9 rule mặc định. [Target tạo rule](../secure-browser-client-qt/CMakeLists.txt#L42) · [Script nhập EasyList](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-client-qt/cmake/ImportEasyList.cmake)
2. Lúc chạy, `main()` tạo SDK bằng `sb_sdk_create(nullptr, &handle)`, nên AdBlock bật mặc định. `main()` chọn file cạnh executable hoặc đường dẫn từ `--rules`, rồi gọi `sb_adblock_load_rules()`. Chọn `--rules .../adblock.rules` sẽ thay toàn bộ bộ mặc định cho lần chạy đó. [Khởi tạo AdBlock trong C API](../secure-browser-sdk/src/api/sdk_api.cpp#L6) · [Chọn và nạp file ở Qt](../secure-browser-client-qt/ui/main.cpp#L48) · [Rule mẫu](../secure-browser-client-qt/rules/adblock.rules)
3. `sb_adblock_load_rules()` gọi `SecurityManager::getAdBlock().loadRules()`. `parseRuleFile()` đọc từng dòng. `addRule()` chuẩn hóa host của `block-domain` rồi đưa vào `m_blockedDomains`. `AdBlockEngine::loadRules()` công bố snapshot mới sau khi parse thành công. [C API nạp rule](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L4) · [Ghi rule domain vào bộ nhớ](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_parser.cpp#L48) · [Công bố snapshot](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L4)

## 2. Request nào bị chặn?

Kết quả dưới đây được xác nhận bằng `sb_adblock_check_request()` với file `easylist.rules` nói trên và AdBlock bật. Các host trong cột rule bị chặn nếu CEF đưa một request phù hợp tới SDK. VnExpress có thể tạo tập request khác nhau tùy phiên tải, thiết bị, vị trí và chiến dịch đang chạy.

| Rule trong file đã nạp | Ví dụ và tác động |
| --- | --- |
| `block-domain s.eclick.vn` | **BLOCK** cho `s.eclick.vn/delivery/inventory.js`. Đây là một script eClick được ghi nhận trên trang chủ. [Tài nguyên của VnExpress](https://beavercheck.com/results/cd295a3f-dba9-42e7-b0b4-a3fad13fef21/content) · [Dịch vụ quảng cáo eClick trên VnExpress](https://eclick.vn/giai-phap/display-ads/) |
| `block-domain g.eclick.vn`, `static.eclick.vn`, `t.eclick.vn` | **BLOCK** cho request HTTP(S) tới các host này và tên miền con của từng host. Báo cáo công khai có tham chiếu tới `static.eclick.vn`. Việc một host có rule chưa cho biết phiên tải cụ thể đã gửi request tới host đó. [Rule eClick](../secure-browser-client-qt/rules/default-adblock.rules#L3) · [Tài nguyên của VnExpress](https://beavercheck.com/results/cd295a3f-dba9-42e7-b0b4-a3fad13fef21/content) |
| `block-domain adp.vnecdn.net`, `la2.vnecdn.net` | **BLOCK** cho hai host được liệt kê. Ví dụ `la2.vnecdn.net/static/device_model_min.js` cũng bị chặn, vì rule áp dụng cho cả host. [Rule VnExpress CDN](../secure-browser-client-qt/rules/default-adblock.rules#L7) · [Script được ghi nhận](https://beavercheck.com/results/cd295a3f-dba9-42e7-b0b4-a3fad13fef21/content) |
| `block-domain securepubads.g.doubleclick.net` | **BLOCK** cho `securepubads.g.doubleclick.net/tag/js/gpt.js`. Các request tới URL khác cùng host, chẳng hạn `/gampad/ads`, cũng khớp. Chặn script `gpt.js` có thể làm các request phụ thuộc vào script đó không phát sinh. [Rule Google Ad Manager](../secure-browser-client-qt/rules/default-adblock.rules#L9) · [Tài nguyên của VnExpress](https://beavercheck.com/results/cd295a3f-dba9-42e7-b0b4-a3fad13fef21/content) · [Google Publisher Tag](https://developers.google.com/publisher-tag/guides/get-started) |
| `block-domain googlesyndication.com` | **BLOCK** cho `pagead2.googlesyndication.com/pagead/js/adsbygoogle.js` và `tpc.googlesyndication.com`, vì cả hai có hậu tố `googlesyndication.com` theo ranh giới dấu chấm. [Rule Google Syndication](../secure-browser-client-qt/rules/default-adblock.rules#L10) · [Tài liệu Google về URL ad tag](https://developers.google.com/publisher-ads-audits/reference/audits/loads-ad-tag-over-https) |
| `block-domain ads.pubmatic.com` | **BLOCK** nếu có request tới host này. `gads.pubmatic.com` là host khác và được **ALLOW** với file mặc định đã kiểm tra. [Rule PubMatic](../secure-browser-client-qt/rules/default-adblock.rules#L11) · [Cách so khớp hậu tố](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp#L9) |

Phần nhập từ EasyList có thể bổ sung các host ngoài 9 rule trên. Ví dụ `adform.net` trả `BLOCK` với bộ đã nhập trước đó và trả `ALLOW` với `default-adblock.rules`. Đây là kết quả đối sánh rule, chưa xác nhận VnExpress gọi host này trong phiên tải nào. [Cách nhập EasyList](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-client-qt/cmake/ImportEasyList.cmake)

## 3. Vì sao vẫn có thể thấy quảng cáo?

| URL hoặc nhóm host đã kiểm tra | Quyết định và ý nghĩa |
| --- | --- |
| `https://vnexpress.net/` và `vcdn1-vnexpress.vnecdn.net` | **ALLOW**. Trang chính và host ảnh bài viết trong mẫu kiểm tra không khớp rule chặn của file hiện có. [Trang chủ](https://vnexpress.net/) · [Tài nguyên ảnh của VnExpress](https://beavercheck.com/results/cd295a3f-dba9-42e7-b0b4-a3fad13fef21/content) |
| `scdn.eclick.vn/delivery/dfp/prebid.js`, `scdn.eclick.vn/delivery/eclick.js` và script `adsbyeclick.js` trên cùng host | **ALLOW**. `scdn.eclick.vn` là host cùng cấp với `s.eclick.vn`. File hiện có thiếu cả `block-domain scdn.eclick.vn` và rule cha `block-domain eclick.vn`. [Các host eClick được khai báo](../secure-browser-client-qt/rules/default-adblock.rules#L3) · [Script được ghi nhận](https://beavercheck.com/results/cd295a3f-dba9-42e7-b0b4-a3fad13fef21/content) |
| Script có đường dẫn chứa `/eclick/` trên `s1cdn.vnecdn.net` | **ALLOW**. Trong file kiểm tra, các rule đều là `block-domain`. Matcher xét host `s1cdn.vnecdn.net` và các hậu tố của host đó. Tên `eclick` xuất hiện trong đường dẫn không tạo ra kết quả `BLOCK`. [Tài nguyên được ghi nhận](https://beavercheck.com/results/cd295a3f-dba9-42e7-b0b4-a3fad13fef21/content) · [Logic matcher](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp#L26) |
| `www.googletagservices.com/tag/js/gpt.js`, `www.googletagmanager.com` và `www.google-analytics.com` | **ALLOW** với file mặc định đã kiểm tra. Nếu chọn file mẫu `adblock.rules` bằng `--rules`, `www.googletagservices.com` chuyển thành **BLOCK** vì file mẫu chứa rule tương ứng. [Rule mẫu của client](../secure-browser-client-qt/rules/adblock.rules#L4) · [Cách chọn rule lúc chạy](../secure-browser-client-qt/ui/main.cpp#L55) |

AdBlock trong source này lọc request theo URL trước khi CEF tải tài nguyên. Logic hiện tại không ẩn phần tử DOM hoặc vùng quảng cáo bằng CSS. Banner nhúng sẵn trong HTML hoặc nội dung quảng cáo được tải từ URL được cho qua vẫn có thể xuất hiện. [Đầu vào của matcher](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp#L26) · [Callback lọc request](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L23)

## 4. Request đi qua hàm nào?

```mermaid
sequenceDiagram
    participant Qt as Qt MainWindow
    participant CEF as CEF / Chromium
    participant Adapter as CefAdapter
    participant Handler as AdBlockRequestHandler
    participant Engine as AdBlockEngine
    participant Matcher as matchRequest()

    Qt->>CEF: sb_browser_navigate() gọi LoadURL(vnexpress.net)
    loop Trang chính và từng tài nguyên CEF tải
        CEF->>Adapter: GetResourceRequestHandler()
        Adapter-->>CEF: AdBlockRequestHandler
        CEF->>Handler: OnBeforeResourceLoad(request)
        Handler->>Engine: getAdBlock().checkRequest(request.GetURL())
        opt AdBlock đang bật
            Engine->>Matcher: matchRequest(snapshot, URL)
            Matcher-->>Engine: ALLOW hoặc BLOCK
        end
        Engine-->>Handler: Tăng bộ đếm và trả quyết định
        alt ALLOW, ví dụ vnexpress.net hoặc scdn.eclick.vn
            Handler-->>CEF: RV_CONTINUE
        else BLOCK tài nguyên phụ, ví dụ s.eclick.vn/delivery/inventory.js
            Handler-->>CEF: RV_CANCEL
        else BLOCK tài liệu chính
            Handler-->>CEF: RV_CONTINUE kèm handler nội bộ
            CEF->>Handler: GetResourceHandler()
            Handler-->>CEF: Trang HTML 403 nội bộ
        end
    end
```

| Điểm xử lý | Hàm và trách nhiệm |
| --- | --- |
| Nhập URL và điều hướng | `MainWindow` xử lý `QLineEdit::returnPressed` và gọi `sb_browser_navigate()`. SDK gọi `GetMainFrame()->LoadURL()`. Chromium tạo request cho trang chính và các tài nguyên tiếp theo. [Sự kiện ở Qt](../secure-browser-client-qt/ui/mainwindow.cpp#L34) · [Điều hướng CEF](../secure-browser-sdk/src/api/browser_api.cpp#L176) |
| Chặn trước khi tải | `CefAdapter::GetResourceRequestHandler()` tạo handler. `AdBlockRequestHandler::OnBeforeResourceLoad()` lấy URL đích bằng `request->GetURL().ToString()` rồi gọi `m_security.getAdBlock().checkRequest(url)` trực tiếp. Callback bên trong SDK dùng cùng engine với C API dùng để kiểm tra độc lập. [Tạo handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L111) · [Lấy URL trong callback](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L23) · [C API kiểm tra request](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/api/adblock_api.cpp#L22) |
| So khớp rule | `AdBlockEngine::checkRequest()` đọc snapshot nếu tính năng đang bật. `matchRequest()` gọi `parseUrl()` để lấy host đã chuẩn hóa và `hasMatchingDomain()` để so host chính xác hoặc theo hậu tố dấu chấm. Matcher ưu tiên ngoại lệ trước các rule chặn. Bộ mặc định đã kiểm tra chỉ có `block-domain`. [Engine](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L13) · [Tách URL](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/url.cpp#L83) · [Thứ tự so khớp](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/rule_matcher.cpp#L26) |
| Áp dụng quyết định trong Chromium | `OnBeforeResourceLoad()` trả `RV_CONTINUE` khi được cho qua. `BLOCK` với tài nguyên phụ trả `RV_CANCEL`, ví dụ một script tải từ `s.eclick.vn`. Nếu URL bị chặn là trang đang điều hướng ở main frame, `GetResourceHandler()` cung cấp trang 403 nội bộ sau khi handler được chuẩn bị thành công. [Nhánh chặn và cho qua](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L27) · [Trả trang nội bộ](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L51) |
| Công tắc và bộ đếm | Nút AdBlock gọi `sb_adblock_set_enabled()` rồi reload. Khi tắt, `checkRequest()` bỏ qua matcher và đếm những lượt đi qua engine vào `Allowed`. `MainWindow::updateStats()` gọi `sb_adblock_get_stats()` mỗi 200 ms sau khi tạo browser. `Blocked` và `Allowed` là tổng số lần đánh giá của instance, không reset khi đổi trang hay bật/tắt và không ghi danh sách domain. [Công tắc AdBlock](../secure-browser-client-qt/ui/mainwindow.cpp#L50) · [Cập nhật thống kê](../secure-browser-client-qt/ui/mainwindow.cpp#L149) · [Cách đếm](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/src/adblock/engine.cpp#L13) |

## 5. Phạm vi kiểm chứng

Ngày 09/12/2026, đã đưa 25 URL mẫu qua C API, lần lượt dùng `easylist.rules` đã sinh, `default-adblock.rules` và `adblock.rules`, rồi lặp lại với file mặc định khi AdBlock tắt. Cả 100 lần gọi trả `SB_OK`. Toàn bộ URL trả `ALLOW` khi tắt, còn bộ đếm tổng của bài kiểm tra là 32 `Blocked` và 68 `Allowed`. Số này thuộc bài kiểm tra C API. [Hợp đồng quyết định và thống kê](https://github.com/vobinhan/secure-browser-adblock-demo/blob/54abf3320c8d6c0e0a1c55f82868f7b98f462d00/secure-browser-sdk/include/secure_browser/adblock.h)

Các ví dụ về tài nguyên trên trang được đối chiếu với báo cáo công khai. Môi trường này không phân giải được `vnexpress.net` khi tải trực tiếp từ workspace, nên chưa thu được log request của một phiên Qt/CEF mở trang. Tập request thực tế có thể khác mẫu kiểm tra. Muốn đối chiếu từng domain trong một phiên Qt, điểm có cả URL và quyết định là `AdBlockRequestHandler::OnBeforeResourceLoad()`, ngay sau lời gọi `checkRequest(url)`. [Báo cáo tài nguyên của VnExpress](https://beavercheck.com/results/cd295a3f-dba9-42e7-b0b4-a3fad13fef21/content) · [Điểm nhận URL và quyết định](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L27)
