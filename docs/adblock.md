# Thiết kế và luồng xử lý AdBlock trong Secure Browser SDK

SDK nhận request qua Public C API, đánh giá **URL đích** theo rule đã nạp và trả `ALLOW` hoặc `BLOCK`. App có thể dùng quyết định đó để hủy tải hoặc hiện trang thông báo. Tài liệu này đi từ lúc caller tạo SDK đến lúc engine xử lý request, cập nhật thống kê và giải phóng instance. [Tích hợp phía CEF](cef-sdk-intergration-bridge.md) · [Điều khiển phía Qt](on_Off_adblock.md)

## 1. Cấu trúc và quyền sở hữu

| Thành phần | File | Trách nhiệm |
|---|---|---|
| Hợp đồng vòng đời | [include/secure_browser/secure_browser.h](../secure-browser-sdk/include/secure_browser/secure_browser.h) | Khai báo opaque handle `sb_sdk_t`, mã lỗi `sb_status_t`, cấu hình `sb_sdk_config_t` và các hàm tạo, hủy, lấy phiên bản. `extern "C"` cung cấp C linkage khi header được include từ C++. `SB_API` điều khiển việc export hoặc import symbol của shared library theo compiler và nền tảng. |
| Hợp đồng AdBlock | [include/secure_browser/adblock.h](../secure-browser-sdk/include/secure_browser/adblock.h) | Khai báo `sb_request_t`, `sb_resource_type_t`, `sb_decision_t`, `sb_adblock_stats_t` và bốn hàm của module. |
| Ranh giới C/C++ | [src/api/sdk_api.cpp](../secure-browser-sdk/src/api/sdk_api.cpp) · [src/api/adblock_api.cpp](../secure-browser-sdk/src/api/adblock_api.cpp) | Kiểm tra tham số, truy cập instance và chuyển exception trong các thao tác có thể ném thành mã lỗi C. |
| SDK Core | [src/sdk_instance.h](../secure-browser-sdk/src/sdk_instance.h) | Định nghĩa nội bộ `struct sb_sdk`. Constructor nhận trạng thái AdBlock ban đầu và khởi tạo trực tiếp member `m_adBlock`. |
| Engine | [src/adblock/engine.h](../secure-browser-sdk/src/adblock/engine.h) · [src/adblock/engine.cpp](../secure-browser-sdk/src/adblock/engine.cpp) | Điều phối nạp rule, đánh giá request, bật/tắt và thống kê. Mỗi engine có một `RuleStore`, một cờ bật/tắt atomic và hai bộ đếm atomic. |
| Dữ liệu rule | [src/adblock/rules.h](../secure-browser-sdk/src/adblock/rules.h) | `RuleSet` có ba tập `unordered_set<string>` cho domain chặn, domain ngoại lệ và URL ngoại lệ. `RuleStore` giữ snapshot hiện hành. |
| Parser và matcher | [src/adblock/rule_parser.cpp](../secure-browser-sdk/src/adblock/rule_parser.cpp) · [src/adblock/rule_matcher.cpp](../secure-browser-sdk/src/adblock/rule_matcher.cpp) | Parser đọc file thành dữ liệu để tra cứu. Matcher nhận một snapshot và trả quyết định cho một request. |
| Chuẩn hóa URL | [src/adblock/url.h](../secure-browser-sdk/src/adblock/url.h) · [src/adblock/url.cpp](../secure-browser-sdk/src/adblock/url.cpp) | `Url` chứa `m_host` và `m_key`. Parser và matcher dùng chung các hàm này để rule và request có cùng cách chuẩn hóa. |

Caller sở hữu handle được tạo bởi `sb_sdk_create()` và giải phóng qua `sb_sdk_destroy()`. Instance sở hữu engine theo giá trị, engine sở hữu rule store theo giá trị, còn snapshot dùng `shared_ptr<const RuleSet>` để mỗi lần đánh giá có thể giữ rule đang dùng tới khi kết thúc.

```plantuml
@startuml
title Sở hữu dữ liệu trong SDK AdBlock
class "Public C API" as API
class "sb_sdk\n(định nghĩa nội bộ của sb_sdk_t)" as Instance
class AdBlockEngine {
    +loadRules(path, lineError)
    +checkRequest(request)
    +setEnabled(isEnabled)
    +getStats()
}
class RuleStore {
    +getSnapshot()
    +publishSnapshot(rules)
}
class RuleSet {
    blockedDomains
    allowedDomains
    allowedUrls
}
API ..> Instance : Truy cập qua handle
Instance *-- AdBlockEngine : m_adBlock
AdBlockEngine *-- RuleStore : m_rules
RuleStore o-- RuleSet : shared_ptr<const RuleSet>
@enduml
```

## 2. Tạo và hủy SDK instance

| Hàm | Logic xử lý |
|---|---|
| `sb_sdk_create(config, sdk)` | Nếu con trỏ đầu ra `sdk` là `nullptr`, trả `SB_ERROR_ARGUMENT`. Gán `*sdk = nullptr` trước khi cấp phát. Dùng `make_unique<sb_sdk>()` với AdBlock bật khi `config == nullptr` hoặc `enable_adblock != 0`. Khi tạo xong, `release()` chuyển quyền sở hữu qua `*sdk` và hàm trả `SB_OK`. Exception trong lúc tạo được đổi thành `SB_ERROR_INTERNAL`, đầu ra vẫn là null. |
| `sb_sdk::sb_sdk(isAdBlockEnabled)` | Khởi tạo member `m_adBlock` với cờ đã tính ở C API. Caller giữ handle tới instance này. |
| `AdBlockEngine::AdBlockEngine(isEnabled)` | Khởi tạo cờ bật/tắt. `RuleStore` bắt đầu với một bộ rule rỗng, `blocked` và `allowed` bắt đầu từ 0. Bật AdBlock với bộ rule rỗng cho phép request. |
| `sb_sdk_version()` | Trả chuỗi tĩnh `"1.0.0"`. Caller đọc trực tiếp giá trị trả về. |
| `sb_sdk_destroy(sdk)` | Gọi `delete sdk`. Giải phóng instance, engine và các member theo vòng đời C++. Chấp nhận null. Caller dừng và đợi tất cả luồng còn dùng handle trước khi hủy. |

```plantuml
@startuml
title Tạo và giải phóng SDK instance
participant Caller
participant "Public C API" as API
participant sb_sdk as Instance
participant AdBlockEngine as Engine
participant RuleStore as Store

Caller -> API : sb_sdk_create(config, &handle)
alt Thiếu địa chỉ nhận handle
    API --> Caller : SB_ERROR_ARGUMENT
else Có địa chỉ nhận handle
    API -> API : *sdk = nullptr
    API -> Instance : make_unique<sb_sdk>(isAdBlockEnabled)
    alt Tạo instance thành công
        Instance -> Engine : Khởi tạo m_adBlock
        Engine -> Store : Khởi tạo snapshot rỗng
        API -> API : release() và ghi *sdk
        API --> Caller : SB_OK và handle
        Caller -> Caller : Sử dụng handle, dừng và đợi các lời gọi còn lại
        Caller -> API : sb_sdk_destroy(handle)
        API -> Instance : delete sdk
        Instance -> Engine : Hủy member m_adBlock
        Engine -> Store : Giải phóng snapshot đang giữ
    else Có C++ exception khi tạo
        API --> Caller : SB_ERROR_INTERNAL và handle null
    end
end
@enduml
```

## 3. Nạp file rule và công bố snapshot

### 3.1. Cách diễn giải file rule

Mỗi dòng có một lệnh và giá trị. Dòng trống hoặc dòng bắt đầu bằng `#` sau khi cắt khoảng trắng được bỏ qua. Ba lệnh được triển khai là `block-domain`, `allow-domain` và `allow-url`. Cả parser lẫn matcher đều chuẩn hóa dữ liệu trước khi ghi hoặc tra tập rule.

```text
# Chặn host này và các subdomain
block-domain ads.example.test
allow-domain trusted.ads.example.test
allow-url HTTPS://ADS.EXAMPLE.TEST.:443/keep.js?v=1
```

| Hàm | Logic xử lý |
|---|---|
| `sb_adblock_load_rules(sdk, path, lineError)` | Nếu có `lineError`, đặt về 0 ngay khi vào hàm. Kiểm tra handle và đường dẫn có nội dung. Dữ liệu hợp lệ được chuyển tới `m_adBlock.loadRules()`. Exception đi qua `catch (...)` và trả `SB_ERROR_INTERNAL`. |
| `AdBlockEngine::loadRules()` | Tạo biến `shared_ptr<const RuleSet> next`, gọi `parseRuleFile()` rồi publish đúng khi status là `SB_OK`. Trả lại status của parser. |
| `parseRuleFile()` | Mở `ifstream`. Dựng `RuleSet` mới và đọc từng dòng bằng `getline()`. Bỏ ba byte BOM UTF-8 khi chúng đứng đầu dòng 1. Gọi `addRule()` cho từng dòng. Dòng lỗi được trả qua `lineError` theo chỉ số từ 1 và kết thúc với `SB_ERROR_RULE`. Lỗi mở hoặc đọc file trả `SB_ERROR_IO`. Sau khi đọc hết thành công, chuyển snapshot mới ra tham số `rules`. |
| `trimRuleLine()` | Tìm ký tự đầu và cuối nằm ngoài nhóm dấu cách, tab và `\r`. Trả `string_view` của phần còn lại hoặc view rỗng nếu toàn dòng là khoảng trắng. Cách này xử lý cả dòng CRLF. |
| `addRule()` | Bỏ qua dòng trống hoặc comment. Tách lệnh ở dấu cách hoặc tab đầu tiên rồi cắt khoảng trắng của giá trị. Với `allow-url`, loại giá trị chứa `#`, dùng `parseUrl(value, true)` và thêm `m_key` vào tập URL. Với hai lệnh domain, dùng `normalizeHost()` trước khi thêm host vào tập tương ứng. Lệnh lạ hoặc giá trị sai khiến hàm trả `false`. Dòng lặp lại chỉ tạo một phần tử trong tập. |
| `RuleStore::publishSnapshot()` | Dùng `std::atomic_store()` để thay con trỏ snapshot hiện hành. Request đã lấy snapshot cũ vẫn giữ một tham chiếu tới bộ rule đó. |
| `RuleStore::getSnapshot()` | Dùng `std::atomic_load()` lấy một bản sao của `shared_ptr<const RuleSet>`. Request giữ bản sao này khi gọi matcher. |

Nạp thành công thay **toàn bộ** bộ rule. File chỉ có comment hoặc dòng trống tạo bộ rule rỗng. Nếu file mới lỗi ở một dòng, kể cả sau nhiều dòng hợp lệ, parser trả lỗi và SDK tiếp tục dùng snapshot trước đó. Việc đọc file và parse chỉ diễn ra khi caller yêu cầu nạp rule.

### 3.2. Sequence nạp và công bố rule

```plantuml
@startuml
title Nạp rule qua C API và công bố snapshot
participant Caller
participant "Public C API" as API
participant AdBlockEngine as Engine
participant "rule_parser.cpp" as Parser
participant "url.cpp" as Url
participant RuleStore as Store

Caller -> API : sb_adblock_load_rules(handle, path, &lineError)
API -> API : Ghi lineError = 0 nếu được cung cấp
alt Handle hoặc đường dẫn thiếu
    API --> Caller : SB_ERROR_ARGUMENT
else Tham số hợp lệ
    API -> Engine : loadRules(path, lineError)
    Engine -> Parser : parseRuleFile(path, lineError, next)
    Parser -> Parser : Mở file và dựng RuleSet mới
    loop Từng dòng cho đến hết file hoặc gặp lỗi
        Parser -> Parser : Bỏ BOM ở dòng đầu, addRule() và trimRuleLine()
        opt Dòng chứa rule
            Parser -> Url : normalizeHost() hoặc parseUrl(value, true)
            Url --> Parser : Host hoặc khóa URL đã chuẩn hóa
            Parser -> Parser : Ghi rule vào tập tương ứng nếu hợp lệ
        end
    end
    alt Đọc và parse thành công
        Parser --> Engine : SB_OK và next
        Engine -> Store : publishSnapshot(next)
        Store -> Store : atomic_store() con trỏ snapshot
    else Lỗi cú pháp hoặc I/O
        Parser --> Engine : SB_ERROR_RULE kèm dòng lỗi hoặc SB_ERROR_IO
        note right of Engine
          Snapshot trước đó tiếp tục được sử dụng.
        end note
    end
    Engine --> API : status
    API --> Caller : status và lineError nếu được yêu cầu
end
@enduml
```

## 4. Chuẩn hóa URL và so khớp rule

### 4.1. Logic các hàm URL

| Hàm | Logic xử lý |
|---|---|
| `isDigit(c)` | Kiểm tra ký tự ASCII từ `0` đến `9`. Được dùng khi đọc IPv4, kiểm tra hostname và port. |
| `toLowerAscii(value)` | Tạo chuỗi mới rồi đổi các ký tự `A–Z` thành `a–z`. Hàm dùng cho scheme và host, còn path và query giữ nguyên ký tự. |
| `isIpv4(host)` | Tách từng octet theo dấu chấm. Mỗi octet có 1–3 chữ số, có giá trị tối đa 255 và chỉ cho số 0 đứng đầu khi octet dài một ký tự. Kết quả hợp lệ khi số octet là bốn. Nơi dùng trong matcher nhận host đã qua chuẩn hóa. |
| `normalizeHost(input)` | Bỏ một dấu chấm cuối hostname, kiểm tra chiều dài tối đa 253 ký tự rồi chuyển chữ thường. Kiểm tra từng nhãn tối đa 63 ký tự, gồm chữ ASCII, số và dấu gạch ngang. Nhãn có nội dung và hai đầu của nhãn khác dấu gạch ngang. Nhãn cuối toàn số cần tạo thành IPv4 thập phân hợp lệ. Nhãn cuối dạng hex bắt đầu bằng `0x` bị loại. Host quốc tế cần ở dạng ASCII punycode trước khi vào SDK. |
| `parseUrl(url, isKeyRequired)` | Kiểm tra byte khoảng trắng hoặc điều khiển, DEL và dấu gạch chéo ngược. Tìm scheme `http` hoặc `https`, tách authority, loại userinfo chứa `@` rồi chuẩn hóa host. Nếu có port, yêu cầu 1–5 chữ số và giá trị tối đa 65535. Bước kiểm tra này cũng loại literal IPv6 khỏi cú pháp URL của matcher hiện tại. |
| Nhánh tạo khóa trong `parseUrl()` | Khi `isKeyRequired` là `true`, ghép `scheme://host`, thêm port nếu khác 80 cho HTTP hoặc 443 cho HTTPS, rồi thêm path và query. Nếu thiếu path hoặc URL đi thẳng tới query, thêm `/`. Bỏ fragment khỏi request. Khi `isKeyRequired` là `false`, hàm trả host với khóa rỗng. |

Các quy tắc trên là ngữ nghĩa của parser trong SDK. Ví dụ, `HTTPS://ADS.EXAMPLE.TEST.:443/keep.js?v=1#intro` có host `ads.example.test` và khóa `https://ads.example.test/keep.js?v=1`. Dòng `allow-url` cần lưu URL không có fragment, còn fragment trong URL request được bỏ khi tạo khóa.

### 4.2. Logic các hàm đánh giá request

| Hàm | Logic xử lý |
|---|---|
| `sb_adblock_check_request(sdk, request, decision)` | Yêu cầu con trỏ đầu ra `decision`. Gán mặc định `ALLOW`, sau đó kiểm tra handle, request và URL khác null, URL có nội dung. Gọi `m_adBlock.checkRequest(*request)` và ghi kết quả vào đầu ra. C API trả `SB_OK` khi engine hoàn tất hoặc `SB_ERROR_INTERNAL` khi bắt được exception. |
| `AdBlockEngine::checkRequest()` | Khởi tạo quyết định `ALLOW`. Đọc `m_isEnabled`. Nếu bật, lấy snapshot và gọi matcher. Sau khi có kết quả, tăng đúng một bộ đếm bằng `fetch_add(1, memory_order_relaxed)` rồi trả quyết định. Khi tắt, tăng `allowed` ngay với quyết định mặc định. |
| `hasMatchingDomain(rules, host)` | Tra toàn bộ host trong tập rule. Với hostname thông thường, thử từng hậu tố sau dấu chấm. Ví dụ, `cdn.ads.example.test` lần lượt tra `ads.example.test`, `example.test` và `test` sau lần tra toàn bộ host. Bỏ qua hậu tố có dạng IPv4. Host IPv4 chỉ tra chính xác. |
| `matchRequest(rules, request)` | Chỉ yêu cầu URL key khi tập ngoại lệ URL có phần tử. URL ngoài cú pháp hỗ trợ trả `ALLOW`. Khi parse thành công, lần lượt tra ngoại lệ URL, ngoại lệ domain, rồi domain chặn. Kết quả mặc định là `ALLOW`. Matcher hiện đọc `request.url`. `source_url` và `resource_type` được giữ trong hợp đồng C cho dữ liệu ngữ cảnh. |

Nếu URL khác rỗng nhưng parser trả `std::nullopt`, matcher trả `ALLOW` và C API vẫn có thể trả `SB_OK`. Nếu URL thiếu hoặc rỗng, C API trả `SB_ERROR_ARGUMENT` trước khi gọi engine. Hai trường hợp này có kết quả đầu ra `ALLOW` nhưng khác mã status và cách tính thống kê.

### 4.3. Sequence kiểm tra request

```plantuml
@startuml
title Đánh giá request và tăng bộ đếm
participant Caller
participant "Public C API" as API
participant AdBlockEngine as Engine
participant RuleStore as Store
participant "rule_matcher.cpp" as Matcher
participant "url.cpp" as Url

Caller -> API : sb_adblock_check_request(handle, &request, &decision)
alt Thiếu con trỏ đầu ra
    API --> Caller : SB_ERROR_ARGUMENT
else Có con trỏ đầu ra
    API -> API : *decision = ALLOW
    alt Handle, request hoặc URL thiếu
        API --> Caller : SB_ERROR_ARGUMENT
    else Tham số hợp lệ
        API -> Engine : checkRequest(*request)
        Engine -> Engine : decision = ALLOW, đọc m_isEnabled
        alt AdBlock bật
            Engine -> Store : getSnapshot()
            Store --> Engine : shared_ptr<const RuleSet>
            Engine -> Matcher : matchRequest(*rules, request)
            Matcher -> Url : parseUrl(request.url, cần khóa ngoại lệ)
            Url --> Matcher : Host và khóa URL, hoặc nullopt
            alt URL ngoài cú pháp hỗ trợ
                Matcher -> Matcher : ALLOW
            else URL khớp allow-url
                Matcher -> Matcher : ALLOW
            else Host khớp allow-domain
                Matcher -> Matcher : ALLOW
            else Host khớp block-domain
                Matcher -> Matcher : BLOCK
            else Các trường hợp còn lại
                Matcher -> Matcher : ALLOW
            end
            Matcher --> Engine : decision
        else AdBlock tắt
            Engine -> Engine : Dùng quyết định ALLOW
        end
        Engine -> Engine : Tăng đúng một bộ đếm
        Engine --> API : decision
        API --> Caller : SB_OK và *decision
    end
end
@enduml
```

Sơ đồ trên thể hiện đường xử lý bình thường và lỗi tham số. Nếu engine phát sinh exception trước khi hoàn tất, C API trả `SB_ERROR_INTERNAL` và giá trị đầu ra đã khởi tạo vẫn là `ALLOW`. Caller nên đọc status cùng với quyết định.

### 4.4. Ví dụ thứ tự ưu tiên

| URL request với file ở mục 3.1 | Quyết định | Lý do |
|---|---|---|
| `https://ads.example.test/banner.js` | `BLOCK` | Domain chặn khớp chính xác. |
| `https://cdn.ads.example.test/banner.js` | `BLOCK` | Domain chặn khớp hậu tố đứng sau dấu chấm. |
| `https://a.trusted.ads.example.test/banner.js` | `ALLOW` | Ngoại lệ domain được xét trước domain chặn. |
| `https://ads.example.test/keep.js?v=1#intro` | `ALLOW` | URL sau chuẩn hóa khớp đúng ngoại lệ. |
| `https://ads.example.test/keep.js?v=2` | `BLOCK` | Query khác ngoại lệ nên matcher tiếp tục tới domain chặn. |
| `https://notads.example.test/banner.js` | `ALLOW` | Tách theo dấu chấm cho các hậu tố khác domain chặn. |
| `file:///ads.example.test` | `ALLOW` | Scheme nằm ngoài cú pháp rule HTTP(S). |

## 5. Bật/tắt, thống kê và truy cập đồng thời

| Hàm | Logic xử lý |
|---|---|
| `sb_adblock_set_enabled(sdk, enabled)` | Trả `SB_ERROR_ARGUMENT` nếu thiếu handle. Chuyển giá trị int thành bool bằng `enabled != 0` và gọi engine rồi trả `SB_OK`. |
| `AdBlockEngine::setEnabled(isEnabled)` | Ghi cờ bằng `m_isEnabled.store()`. Snapshot và bộ đếm tiếp tục thuộc cùng SDK instance. Request đọc cờ lúc đánh giá. |
| `sb_adblock_get_stats(sdk, stats)` | Kiểm tra handle và địa chỉ nhận thống kê. Gán kết quả từ engine vào `*stats` và trả `SB_OK`. Tham số thiếu trả `SB_ERROR_ARGUMENT`. |
| `AdBlockEngine::getStats()` | Đọc lần lượt hai biến atomic bằng `load(memory_order_relaxed)`. Trả cả hai trong `sb_adblock_stats_t`. Nếu có request song song, hai số có thể phản ánh hai thời điểm khác nhau. |

Bộ đếm cộng dồn từ lúc tạo handle. `allowed` gồm request vượt qua matcher và request đi qua khi AdBlock tắt. Thống kê chỉ tính các lần đánh giá hoàn tất trong engine. Một request có thể đang dùng cờ hoặc snapshot đã đọc trước lúc caller đổi trạng thái. Cờ, snapshot và thống kê là các thao tác độc lập.

```plantuml
@startuml
title Bật tắt AdBlock và đọc thống kê
participant Caller
participant "Public C API" as API
participant AdBlockEngine as Engine
participant "Cờ và bộ đếm atomic" as State

Caller -> API : sb_adblock_set_enabled(handle, 0 hoặc 1)
API -> Engine : setEnabled(enabled != 0)
Engine -> State : m_isEnabled.store(isEnabled)
API --> Caller : SB_OK

Caller -> API : sb_adblock_get_stats(handle, &stats)
API -> Engine : getStats()
Engine -> State : Đọc blocked với relaxed
Engine -> State : Đọc allowed với relaxed
Engine --> API : sb_adblock_stats_t
API --> Caller : SB_OK và *stats

note over Caller, State
  Kiểm tra request có thể chạy đồng thời với hai lời gọi trên
  khi handle còn hợp lệ.
end note
@enduml
```

## 6. Design pattern và khả năng mở rộng

### 6.1. Pattern có trong source hiện tại

| Pattern hoặc kỹ thuật | Vị trí và lý do sử dụng |
|---|---|
| **Facade qua C API** | Caller dùng một nhóm hàm C để tạo SDK, nạp rule và đánh giá. Các hàm API điều phối việc truy cập engine. Đây là một ranh giới để thêm giao diện tính năng mới theo từng module. |
| **Opaque handle** | `sb_sdk_t` giấu layout của `struct sb_sdk` khỏi public header. SDK có thể thêm state vào struct nội bộ và giữ nguyên hợp đồng của các hàm C hiện hữu. |
| **Composition** | `sb_sdk` sở hữu `AdBlockEngine`, engine sở hữu `RuleStore`. Mỗi đối tượng chịu trách nhiệm cho một phần, và vòng đời các phần gắn với instance sở hữu. Parser và matcher là các hàm độc lập, phù hợp với nhiệm vụ chuyển đổi và tra cứu hiện tại. |
| **Factory function và RAII** | `sb_sdk_create()` là hàm tạo instance. `unique_ptr` giữ quyền sở hữu trong lúc khởi tạo. `ifstream` và `shared_ptr` quản lý vòng đời file và bộ rule theo scope. |
| **Immutable snapshot** | Parser dựng bộ rule riêng rồi chuyển sang `shared_ptr<const RuleSet>`. `RuleStore` đổi snapshot bằng thao tác atomic. Kiểu thiết kế này giải quyết việc reload rule trong lúc nhiều request đang so khớp. |

Adapter nằm ở ranh giới App trong `RequestBridge` và `sdk::AdBlock`. Trong SDK, `AdBlockEngine::checkRequest()` gọi trực tiếp `matchRequest()`. **Strategy là lựa chọn về sau** nếu một tính năng có nhiều thuật toán cùng hợp đồng và cần chọn thuật toán khi chạy. Điểm mở rộng hiện tại nằm ở composition, public C API theo module và việc tách parser, matcher, store khỏi luồng điều phối của engine. [Adapter phía App](cef-sdk-intergration-bridge.md#3-nối-callback-request-đến-c-api)

### 6.2. Thêm một tính năng theo cấu trúc hiện tại

Ví dụ, khi triển khai **Popup Blocker**, có thể thêm policy trong `src/popup/`, cho `sb_sdk` sở hữu `PopupEngine` và cung cấp C API qua header `include/secure_browser/popup.h`. Tính năng mới dùng cùng vòng đời handle. API mới nên có cấu trúc request và hàm cấu hình riêng để giữ layout hiện có của `sb_sdk_config_t`, `sb_request_t` và `sb_adblock_stats_t`.

App lấy URL nguồn, URL đích, kiểu mở và cờ thao tác người dùng từ `BrowserClient::OnBeforePopup()`, rồi chuyển dữ liệu sang API popup. SDK đánh giá policy, còn App xử lý quyết định mở hoặc hủy cửa sổ. Test policy có thể chạy qua C API độc lập với CEF. [Callback hiện tại phía App](../secure-browser-app/cef/client/browser_client.cpp) · [SDK instance](../secure-browser-sdk/src/sdk_instance.h)

| Tính năng | Dữ liệu và ranh giới cần thiết kế riêng |
|---|---|
| Tracker Protection | Xác định nguồn, đích và ngữ cảnh bên thứ ba. Nếu cùng đánh giá một request với AdBlock, xác định cách kết hợp các quyết định và cách tính bộ đếm. |
| Script Blocker | Xác định yêu cầu là lọc tài nguyên script tải về hay kiểm soát quyền chạy JavaScript của trang. Đây là hai luồng tích hợp có dữ liệu đầu vào khác nhau. |
| Cookie Control | Mô hình hóa thao tác gửi hoặc lưu cookie và ngữ cảnh của cookie. |
| Popup Blocker | Mô hình hóa yêu cầu mở cửa sổ và tín hiệu thao tác người dùng. |

Rule store hiện thuộc module AdBlock. Các module có thể dùng cơ chế snapshot tương tự khi cần nạp rule đồng thời. Việc dùng chung parser, store hoặc cấu hình phù hợp khi các module có cùng ngữ nghĩa dữ liệu và vòng đời.

## 7. Build và kiểm thử

```bash
./scripts/build.sh sdk
ctest --test-dir build/sdk --output-on-failure --no-tests=error
```

CMake build cùng nhóm mã nguồn thành thư viện tĩnh và động, xuất `SecureBrowser::static` và `SecureBrowser::shared` cùng các public header. Tệp cấu hình của package tải target đã export và dependency `Threads`. [CMake SDK](../secure-browser-sdk/CMakeLists.txt) · [Cấu hình package](../secure-browser-sdk/cmake/SecureBrowserConfig.cmake.in)

| Bài kiểm thử | Hành vi được kiểm tra |
|---|---|
| `sdk_static` và `sdk_shared` | Cùng một chương trình C kiểm tra domain, ngoại lệ URL, chuẩn hóa, bật/tắt, thống kê, file rule lỗi giữ snapshot cũ và các mã lỗi đầu vào. [adblock_test.c](../secure-browser-sdk/tests/adblock_test.c) |
| `sdk_concurrency` | Bốn luồng đánh giá request trong lúc một luồng nạp rule và đổi cờ. Sau khi đợi tất cả luồng đọc, tổng `blocked + allowed` bằng số lần đánh giá. [concurrency_test.cpp](../secure-browser-sdk/tests/concurrency_test.cpp) |

Đã build SDK và chạy đạt cả ba bài kiểm thử trên Linux.
