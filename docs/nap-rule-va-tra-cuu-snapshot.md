# Từ file rule đến quyết định cho một request CEF

Trong bản SDK có CEF, mỗi `sb_sdk_t` sở hữu một `SecurityManagerAdapter`. Manager giữ **một chỉ mục rule tài nguyên cho instance đó**. Khi ứng dụng nạp file hoặc đổi trạng thái AdBlock, manager dựng một `RuleIndex` mới trong RAM. Khi Chromium sắp tải một tài nguyên, callback lấy một bản tham chiếu đến chỉ mục đang có hiệu lực rồi tra theo host, URL và ngữ cảnh của chính tài nguyên đó. AdBlock là module duy nhất đang cung cấp rule cho đường xử lý này. [SDK instance](../secure-browser-sdk/src/sdk_core/sdk_instance.h) · [SecurityManagerAdapter](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L43)

## Mục lục

- [Chỉ mục nằm ở đâu và request liên quan đến module nào?](#chỉ-mục-nằm-ở-đâu-và-request-liên-quan-đến-module-nào)
- [1. Điều gì xảy ra khi nạp file hoặc gạt công tắc?](#1-điều-gì-xảy-ra-khi-nạp-file-hoặc-gạt-công-tắc)
  - [Từ ổ đĩa vào RAM qua dòng lệnh nào?](#từ-ổ-đĩa-vào-ram-qua-dòng-lệnh-nào)
- [2. Bên trong chỉ mục có gì?](#2-bên-trong-chỉ-mục-có-gì)
  - [SDK dựng RuleIndex trong RAM như thế nào?](#sdk-dựng-ruleindex-trong-ram-như-thế-nào)
- [3. Tra từng bước cho một request](#3-tra-từng-bước-cho-một-request)
- [4. Nếu thêm module lọc tài nguyên thứ hai](#4-nếu-thêm-module-lọc-tài-nguyên-thứ-hai)
  - [Cách nạp](#cách-nạp)
  - [Cách tra khi hai module cùng khớp](#cách-tra-khi-hai-module-cùng-khớp)
  - [Khi dữ kiện ban đầu chưa đủ](#khi-dữ-kiện-ban-đầu-chưa-đủ)
- [Phạm vi đã đối chiếu](#phạm-vi-đã-đối-chiếu)

## Chỉ mục nằm ở đâu và request liên quan đến module nào?

**1. File chỉ mục có định dạng gì?** SDK hiện không tạo file chỉ mục trên đĩa. File đuôi `.rules` là **văn bản đầu vào**, mỗi dòng có thể chứa một rule, ví dụ `block-domain scdn.eclick.vn`. Khi nạp, SDK dựng **đối tượng C++ `RuleIndex` trong RAM**. Đối tượng này chứa bảng băm `m_domainRules` để tra host và danh sách `m_urlRules` để so mẫu URL. Ở lần khởi động kế tiếp, Qt đọc lại file rule để SDK dựng lại chỉ mục. [Đọc file](../secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp#L42) · [Cấu trúc chỉ mục](../secure-browser-sdk/src/security_manager/rule_index.h#L55)

**2. Snapshot dùng chung hay riêng cho từng module?** Mỗi SDK instance có **một snapshot đang có hiệu lực**. Snapshot đó chính là một phiên bản bất biến của `RuleIndex`. Mỗi module giữ một mục cấu hình riêng gồm tên, trạng thái bật/tắt và vector rule. Khi dựng snapshot, SDK đưa rule của **tất cả module lọc tài nguyên đang bật** vào cùng hai cấu trúc tra cứu. Khi công bố snapshot mới, các request đã lấy snapshot cũ vẫn đọc được phiên bản cũ đến khi xử lý xong. [Cấu hình theo module](../secure-browser-sdk/src/security_manager/rule_index.h#L32) · [Dựng chỉ mục chung](../secure-browser-sdk/src/security_manager/rule_index.cpp#L39) · [Công bố snapshot](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L78)

**3. SDK biết request liên quan đến module nào bằng cách nào?** Module sở hữu **rule**. CEF gửi URL và ngữ cảnh của request. Khi dựng chỉ mục, SDK lưu `{module, &rule}` cho mỗi mục. Khi `findMatches()` tìm thấy rule thỏa cả mẫu lẫn điều kiện, câu lệnh `matches[entry.module].rules.push_back(entry.rule)` ghi nhận module tương ứng. Một request có thể khớp với không, một hoặc nhiều module. [Gắn tên module](../secure-browser-sdk/src/security_manager/rule_index.cpp#L45) · [Gom các rule khớp](../secure-browser-sdk/src/security_manager/rule_index.cpp#L79)

| Kết quả tra cùng một request | Quyết định trả về CEF |
| --- | --- |
| Không có rule khớp | Allow mặc định. |
| AdBlock và Tracker đều kết luận Allow | Allow. |
| AdBlock có ngoại lệ Allow, Tracker có rule Block chắc chắn | Block. Ngoại lệ chỉ có hiệu lực trong AdBlock. |
| AdBlock kết luận Block chắc chắn, Tracker còn cần xác minh | Block ngay. Kết quả của Tracker không thể đổi quyết định cuối. |
| AdBlock cho phép, Tracker còn cần xác minh và có thể chặn | Tạm chờ riêng request đó nếu đã lập lịch xác minh. Sau khi xét kết quả hoặc dùng giá trị dự phòng, manager chốt Allow hoặc Block. |

Tracker trong bảng là module minh họa. Hiện chỉ AdBlock cấp rule trong ứng dụng. Manager xét ưu tiên **bên trong từng module**, rồi tổng hợp thành **một quyết định cuối cho request**. [Logic quyết định](../secure-browser-sdk/src/security_manager/rule_index.cpp#L137) · [Xử lý kết quả tại CEF](../secure-browser-sdk/src/cef_adapter/resource_request_handler.cpp#L73)

## 1. Điều gì xảy ra khi nạp file hoặc gạt công tắc?

Qt chép `rules/easylist.rules` thành `bin/adblock.rules` khi cấu hình build. Lúc khởi động, `main()` gọi `sb_sdk_adblock_load_rules()` với đường dẫn cạnh executable. Mặc định AdBlock vẫn tắt. Nếu chạy với `--adblock-rules <path>`, Qt nạp file được chỉ định và gọi thêm `sb_sdk_adblock_set_enabled(sdk, 1)` sau khi nạp thành công. Khi người dùng gạt công tắc, `MainWindow::setAdBlockEnabled()` đổi trạng thái rồi yêu cầu tải lại trang nếu browser đã được tạo. Muốn áp dụng nội dung file vừa chỉnh trong cùng phiên, host phải gọi lại hàm nạp. [CMake của Qt](../secure-browser-client-qt/CMakeLists.txt#L19) · [Khởi động Qt](../secure-browser-client-qt/ui/main.cpp#L56) · [Công tắc AdBlock](../secure-browser-client-qt/ui/mainwindow.cpp#L164)

```mermaid
sequenceDiagram
    participant Qt as Qt client
    participant API as Browser C API
    participant M as SecurityManagerAdapter
    participant L as AdBlockLoader
    participant P as BasicRuleParser
    participant I as RuleIndex
    Qt->>API: sb_sdk_adblock_load_rules(sdk, path)
    API->>M: loadAdBlockRules(path)
    M->>L: loadFromFile(path) → loadFromStream(stream)
    loop Từng dòng trong file
        L->>P: parseLine(line)
        P-->>L: ParsedRule hoặc nullopt
    end
    alt Đọc hết file thành công
        M->>L: getStorage()
        L-->>M: shared_ptr đến RuleStorage vừa tạo
        M->>M: updateAdBlockRules → makeAdBlockRules
        M->>I: publishRules dựng chỉ mục với trạng thái bật/tắt hiện tại
        M->>M: atomic_store vào m_index
        API-->>Qt: SB_OK
    else Lỗi đọc hoặc có byte NUL
        M-->>API: IO_ERROR hoặc INVALID_TEXT
        API-->>Qt: SB_ERROR_IO hoặc SB_ERROR_ARGUMENT
    end
    Qt->>API: sb_sdk_adblock_set_enabled(sdk, 1)
    API->>M: setAdBlockEnabled(true)
    opt Trạng thái thực sự thay đổi
        M->>I: Dựng lại chỉ mục từ rule trong RAM
        M->>M: atomic_store vào m_index
    end
```

| Bước | Hàm và dữ liệu được tạo |
| --- | --- |
| 1. Đọc | `loadAdBlockRules(path)` giữ `m_updateMutex` cho lần cập nhật và tạo một loader cục bộ. Loader đọc file theo dòng và bỏ BOM UTF-8 ở đầu dòng đầu tiên nếu có. |
| 2. Phân loại | `BasicRuleParser::parseLine()` nhận diện domain chặn, domain ngoại lệ, mẫu URL và CSS. `dispatchRule()` đưa kết quả vào từng nhóm của `RuleStorage`. Dòng chú thích, dòng trống hoặc cú pháp chưa hỗ trợ như wildcard và regex được tính vào `ignoredLines`. |
| 3. Chuyển sang rule chung | Khi loader trả `OK`, `makeAdBlockRules()` chuyển bốn nhóm rule mạng thành `vector<ResourceRule>`. Mỗi rule có mẫu, bit điều kiện, hành động và ưu tiên. Selector CSS chỉ có ở bước parse và không tham gia quyết định tải tài nguyên. |
| 4. Công bố | `updateAdBlockRules()` sao cấu hình hiện tại, thay vector của khóa `"adblock"` và giữ trạng thái bật/tắt. `publishRules()` dựng trọn `RuleIndex(next)` trước khi đổi cấu hình và `std::atomic_store(&m_index, …)`. Từ đây request mới có thể lấy chỉ mục mới. |

Có hai đối tượng dễ nhầm. **`RuleStorage`** là kết quả parse của một lần nạp AdBlock. Loader cục bộ công bố nó cho manager qua `getStorage()`. **`RuleIndex`** là snapshot chung mà callback CEF thực sự tra. Nó giữ danh sách rule đã chuyển đổi của các module và tổ chức những rule đang bật để tra cứu. [Parser](../secure-browser-sdk/src/security_manager/adblock/rule_parser.cpp#L142) · [Loader](../secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp#L42) · [Chuyển rule AdBlock](../secure-browser-sdk/src/security_manager/rule_index.cpp#L116) · [Công bố chỉ mục](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L71)

**Hệ quả khi chạy**

- **Nạp lúc tắt** lưu vector rule vào cấu hình. **Bật** đưa các rule đó vào chỉ mục tra cứu. **Tắt** loại chúng khỏi phần tra cứu nhưng giữ vector để lần bật sau dùng lại. Gọi bật/tắt với đúng trạng thái hiện tại trả về ngay.
- **Nạp lại lúc bật** thay toàn bộ bộ rule AdBlock sau khi thành công. Lỗi mở/đọc file hoặc byte NUL giữ snapshot cũ. Một file rỗng, chỉ có chú thích hoặc toàn dòng bị bỏ qua vẫn nạp thành công và có thể thay bộ rule đang chặn bằng bộ rỗng. [Ánh xạ mã lỗi C API](../secure-browser-sdk/src/api/browser_adblock_api.cpp#L8) · [Điều kiện kết thúc nạp](../secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp#L66)
- **Nạp lại trong khi có request**. Giả sử A đã lấy snapshot S1. Manager dựng S2 và công bố khi hoàn tất. A tiếp tục dùng S1 nhờ `shared_ptr<const RuleIndex>`. B lấy snapshot sau thời điểm công bố sẽ dùng S2. Chỉ các thao tác ghi cấu hình AdBlock cần lấy `m_updateMutex`. Request đọc trực tiếp snapshot đã công bố. S1 được giải phóng khi tham chiếu cuối cùng được thả. S1 và S2 chỉ là tên minh họa. [Đường ghi](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L49) · [Đường đọc](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L147)

### Từ ổ đĩa vào RAM qua dòng lệnh nào?

Giả sử file `adblock.rules` có dòng `block-domain scdn.eclick.vn`. Dòng này đi qua hai thao tác.

1. **Đọc vào bộ nhớ của tiến trình.** `std::ifstream stream(path, std::ios::binary)` mở file. Mỗi lần `std::getline(stream, rawLine)` thành công, biến `std::string rawLine` chứa nội dung một dòng. Parser đọc chuỗi này và loader lưu domain vào `RuleStorage::blockedDomains`. Vì domain đã được lưu riêng, loader có thể dùng lại `rawLine` cho dòng tiếp theo. [Mở file](../secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp#L44) · [Đọc từng dòng](../secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp#L60) · [Lưu domain](../secure-browser-sdk/src/security_manager/adblock/rule_loader.cpp#L15)
2. **Tạo chỉ mục ngay trong bộ nhớ đó.** Sau khi đọc xong, manager chuyển dữ liệu đã parse thành vector rule. `std::make_shared<const RuleIndex>(next)` cấp phát bộ nhớ và gọi constructor. Khi AdBlock bật, constructor thêm mục vào `m_domainRules["scdn.eclick.vn"]`. Bảng băm và vector tự quản lý vùng nhớ cần cho mục mới. Đến lệnh `std::atomic_store(&m_index, …)`, chỉ mục đã ở trong RAM. Lệnh này công bố con trỏ để các request lấy đúng snapshot. [Tạo và công bố chỉ mục](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L71) · [Ghi mục tra cứu](../secure-browser-sdk/src/security_manager/rule_index.cpp#L45)

Sau đó file có thể đóng. Khi CEF nhận request, SDK tra bảng đã dựng trong RAM. Vì vậy, sửa file trên đĩa chỉ ảnh hưởng đến request sau khi host gọi nạp lại thành công. [Đường đọc của request](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L147)

## 2. Bên trong chỉ mục có gì?

Dùng bốn dòng dưới đây làm bộ rule cho các ví dụ tiếp theo. Dòng đầu cũng có trong bộ EasyList cục bộ của Qt. Ba dòng sau minh họa ngoại lệ, điều kiện và cách chọn nơi lưu. [Bộ rule của Qt](../secure-browser-client-qt/rules/easylist.rules#L8)

```text
block-domain scdn.eclick.vn
@@/essential.js$script
/banner.gif$image,third-party
||img.example.org^$image
```

Khi AdBlock bật, `RuleIndex::RuleIndex()` tạo hai cấu trúc tra cứu từ vector của module. Mỗi mục giữ tên module và con trỏ tới rule. Snapshot giữ cấu hình `m_modules` cùng các vector bất biến, nên tên và con trỏ còn hợp lệ trong suốt vòng đời snapshot. [Kiểu dữ liệu và quyền sở hữu](../secure-browser-sdk/src/security_manager/rule_index.h#L25) · [Hàm dựng chỉ mục](../secure-browser-sdk/src/security_manager/rule_index.cpp#L39)

| Dòng | Nơi tìm trong snapshot | Module | Hành động | Ưu tiên | Bit bắt buộc |
| --- | --- | --- | --- | ---: | --- |
| 1 | Bảng băm `m_domainRules["scdn.eclick.vn"]` | adblock | Block | 2 | Không có |
| 2 | Danh sách `m_urlRules`, mẫu `/essential.js` | adblock | Allow | 3 | SCRIPT |
| 3 | Danh sách `m_urlRules`, mẫu `/banner.gif` | adblock | Block | 1 | IMAGE và THIRD_PARTY |
| 4 | Bảng băm `m_domainRules["img.example.org"]` | adblock | Block | 1 | IMAGE |

Dòng 4 cho thấy **vị trí tra cứu** và **mức ưu tiên** được xác định ở hai bước riêng. Parser xếp domain có option vào nhóm URL và đặt `isDomainAnchor = true`. Vì thế rule có ưu tiên của nhóm URL chặn, nhưng được tìm bằng khóa host. Bốn mức đầy đủ của AdBlock, từ cao đến thấp, là **4 ngoại lệ domain → 3 ngoại lệ URL → 2 chặn domain → 1 chặn URL**. [Parse domain kèm option](../secure-browser-sdk/src/security_manager/adblock/rule_parser.cpp#L121) · [Gán ưu tiên](../secure-browser-sdk/src/security_manager/rule_index.cpp#L116)

### SDK dựng RuleIndex trong RAM như thế nào?

**Bước 1. Chuẩn bị dữ liệu đầu vào.** Khi tạo SDK, manager dựng một chỉ mục rỗng với AdBlock đang tắt. Sau lần nạp file thành công, `updateAdBlockRules()` gọi `makeAdBlockRules(storage)` để tạo một vector chứa các rule mạng. Manager sao cấu hình hiện tại sang biến `next` và thay vector tại khóa `"adblock"`. Khi người dùng chỉ gạt công tắc, `next` dùng lại vector đã nạp và chỉ đổi `isEnabled`. [Khởi tạo manager](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L43) · [Nạp và bật/tắt](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L71)

**Bước 2. Cấp phát đối tượng.** Trong `publishRules()`, dòng `std::make_shared<const RuleIndex>(next)` cấp phát bộ nhớ cho đối tượng và gọi constructor `RuleIndex(next)`. Danh sách khởi tạo `m_modules(modules)` sao chép bảng cấu hình vào đối tượng mới. Mỗi mục cấu hình chứa một `shared_ptr` tới vector rule bất biến, vì thế snapshot có quyền giữ vector sống mà không phải sao chép từng rule. Hai cấu trúc tra cứu ban đầu đều rỗng. [Kiểu ModuleRules và RuleIndex](../secure-browser-sdk/src/security_manager/rule_index.h#L32) · [Constructor](../secure-browser-sdk/src/security_manager/rule_index.cpp#L39)

**Bước 3. Điền hai cấu trúc tra cứu.** Constructor duyệt các module trong `m_modules`, bỏ qua module đang tắt và duyệt vector của từng module đang bật. Với mỗi rule, đoạn code sau lưu một `Entry` gồm tên module và địa chỉ của rule trong vector. [Vòng lặp dựng chỉ mục](../secure-browser-sdk/src/security_manager/rule_index.cpp#L41)

```cpp
if (rule.pattern.isDomainAnchor) {
    m_domainRules[rule.pattern.pattern].push_back({module, &rule});
} else {
    m_urlRules.push_back({module, &rule});
}
```

Chẳng hạn, với hai dòng đầu của ví dụ trên và AdBlock đang bật, các tham chiếu trong RAM có dạng sau. A và B là tên minh họa cho hai phần tử trong cùng vector.

```text
m_modules["adblock"].rules ──► vector chứa A và B
                               A = Block domain "scdn.eclick.vn", ưu tiên 2
                               B = Allow mẫu "/essential.js", cần SCRIPT, ưu tiên 3

m_domainRules["scdn.eclick.vn"] ──► [{module = "adblock", rule = &A}]
m_urlRules                      ──► [{module = "adblock", rule = &B}]
```

Nếu khóa domain chưa xuất hiện, toán tử `[]` tạo danh sách rỗng tại khóa đó rồi `push_back()` thêm entry đầu tiên. Rule tiếp theo cùng domain sẽ được thêm vào cùng danh sách. Tại bước này SDK mới tổ chức rule theo khóa. Việc xét URL của một request và sắp ưu tiên các rule khớp diễn ra sau, trong `findMatches()`. [Dựng bảng](../secure-browser-sdk/src/security_manager/rule_index.cpp#L45) · [Tra bảng và sắp ưu tiên](../secure-browser-sdk/src/security_manager/rule_index.cpp#L65)

**Bước 4. Công bố và sử dụng.** Khi constructor hoàn tất, `publishRules()` cập nhật cấu hình bằng `m_modules.swap(next)`, rồi công bố đối tượng hoàn chỉnh bằng `std::atomic_store(&m_index, std::move(index))`. Request tiếp theo gọi `std::atomic_load(&m_index)` và nhận một tham chiếu sở hữu snapshot. Nếu có lần nạp khác trong lúc request đang chạy, tham chiếu này giữ cả snapshot và các vector của nó sống, nên các địa chỉ như `&A` và `&B` vẫn hợp lệ. [Công bố](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L78) · [Request lấy snapshot](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L147)

## 3. Tra từng bước cho một request

Giả sử CEF cung cấp URL `https://img.scdn.eclick.vn/essential.js?v=2#top`, loại `RT_SCRIPT`, header `Sec-Fetch-Site: cross-site`. AdBlock đang bật với đúng bốn dòng ở trên. **Kết quả là Allow**, dù host nằm dưới domain bị chặn.

1. **Lấy dữ kiện từ CEF.** `CefAdapter::GetResourceRequestHandler()` tạo handler cho request. Trong `OnBeforeResourceLoad()`, handler lấy URL của tài nguyên, đổi `RT_SCRIPT` thành `SCRIPT` và `cross-site` thành `THIRD_PARTY`. Với `same-site` hoặc `same-origin` thì chọn `FIRST_PARTY`. Khi header chưa xác định được ngữ cảnh, handler so origin với initiator. Nếu vẫn chưa rõ thì giữ `UNKNOWN`. [Tạo handler](../secure-browser-sdk/src/cef_adapter/cef_adapter.cpp#L12) · [Đọc dữ kiện CEF](../secure-browser-sdk/src/cef_adapter/resource_request_handler.cpp#L13)
2. **Lấy một snapshot.** `checkResourceRequest()` gọi `std::atomic_load(&m_index)` một lần. Nếu URL là con trỏ null hoặc cả hai cấu trúc tra cứu đều rỗng, manager đếm Allow và trả ngay. Với ví dụ này, manager gộp hai bit `OPT_SCRIPT | OPT_THIRD_PARTY` rồi gọi `index->findMatches(url, options)`. [Điểm vào của manager](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L147)
3. **Chuẩn hóa khóa.** `findMatches()` bỏ phần từ dấu `#` trở đi. URL dùng để so chuỗi vẫn chứa `?v=2`. `getHttpHost()` tách host HTTP(S), chuẩn hóa chữ thường ASCII, bỏ dấu chấm cuối nếu có và tách port hợp lệ khỏi host. Nếu helper không lấy được host hợp lệ thì hàm trả tập khớp rỗng. [Xử lý URL](../secure-browser-sdk/src/security_manager/adblock/url.cpp#L66) · [Bắt đầu tra cứu](../secure-browser-sdk/src/security_manager/rule_index.cpp#L65)
4. **Tra bảng domain.** Code gọi `m_domainRules.find()` lần lượt với `img.scdn.eclick.vn` → `scdn.eclick.vn` → `eclick.vn` → `vn`. Khóa thứ hai có dòng 1. Điều kiện `(required & options) == required` đúng vì rule này yêu cầu 0 bit. Kết quả tạm thời là `adblock → [Block 2]`. Cắt từng nhãn tại dấu chấm giúp phân biệt `a.scdn.eclick.vn` với `notscdn.eclick.vn`. Host chỉ gồm chữ số và dấu chấm, ví dụ IPv4, chỉ tra khóa chính xác. [Vòng lặp tra domain](../secure-browser-sdk/src/security_manager/rule_index.cpp#L76)
5. **So các mẫu URL.** Code duyệt từng entry trong `m_urlRules` và gọi `matchesUrlRule()`. Dòng 2 đủ bit SCRIPT và URL chứa chuỗi `/essential.js`. Dòng 3 thiếu bit IMAGE. So chuỗi dùng `url.find(pattern)` và phân biệt hoa thường. Bây giờ nhóm `adblock` có cả `Block 2` và `Allow 3`. [Vòng lặp mẫu URL](../secure-browser-sdk/src/security_manager/rule_index.cpp#L94) · [Điều kiện khớp mẫu](../secure-browser-sdk/src/security_manager/adblock/rule_matcher.cpp#L58)
6. **Xét ưu tiên và trả về CEF.** `findMatches()` sắp rule khớp theo ưu tiên giảm dần **trong từng module**, khi bằng ưu tiên thì Block đứng trước Allow. Ở đây Allow 3 đứng đầu nhóm AdBlock. `resolveResourceRules()` kết luận Allow vì chỉ có module này. Handler trả `RV_CONTINUE`. Nếu rule đứng đầu AdBlock là Block thì manager tăng bộ đếm chặn và trả Block ngay, handler trả `RV_CANCEL`. Nếu mọi nhóm đều rỗng thì mặc định Allow. [Sắp xếp ứng viên](../secure-browser-sdk/src/security_manager/rule_index.cpp#L99) · [Chốt quyết định](../secure-browser-sdk/src/security_manager/rule_index.cpp#L137) · [Trả kết quả cho CEF](../secure-browser-sdk/src/cef_adapter/resource_request_handler.cpp#L94)

Có thể đổi từng dữ kiện để thấy bước nào làm kết quả thay đổi. Bảng dùng cùng snapshot bốn rule ở mục 2.

| Request | Kết quả | Bước quyết định |
| --- | --- | --- |
| Script `https://img.scdn.eclick.vn/other.js` | Block | Chỉ dòng 1 khớp. |
| Ảnh `https://static.example.org/banner.gif`, third-party | Block | Dòng 3 khớp chuỗi và đủ cả hai bit. |
| Cùng ảnh đó, first-party hoặc chưa rõ party | Allow | Thiếu bit THIRD_PARTY cho dòng 3, các rule khác cũng không khớp. |
| Ảnh `https://img.example.org/logo.png` | Block | Dòng 4 khớp host và đủ bit IMAGE. |
| Script `https://img.example.org/app.js` | Allow | Tìm thấy khóa host của dòng 4 nhưng thiếu bit IMAGE. |

**Chi phí tra cứu nằm ở đâu?** Mỗi request tra bảng băm theo số nhãn của host và chỉ xét các entry trong những khóa tìm thấy. Với mẫu URL không neo domain, request vẫn quét toàn bộ danh sách mẫu đang bật, kể cả khi đã tìm được domain khớp. Sau đó mới sắp các rule thực sự khớp trong từng nhóm. Với nhiều rule chuỗi, phần quét URL vẫn tăng theo kích thước danh sách này. Đường request không mở file rule hay gọi từng module đang bật. Callback đi qua `RuleIndex::findMatches()`, dùng chung các hàm so khớp với matcher và nhận quyết định từ manager. [Hai vòng tra cứu](../secure-browser-sdk/src/security_manager/rule_index.cpp#L65) · [Nơi manager gọi chỉ mục](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L155)

## 4. Nếu thêm module lọc tài nguyên thứ hai

Giả sử tích hợp thêm **Tracker Protection** và muốn chặn script third-party dưới `scdn.eclick.vn`. SDK hiện có điểm mở rộng C++ nội bộ `SecurityManagerAdapter::publishModuleRules()`. Phần đọc file Tracker, thao tác cấu hình từ host và module Tracker thật vẫn cần được triển khai. C API hiện chỉ công bố điều khiển AdBlock. [Điểm mở rộng nội bộ](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L96) · [C API AdBlock](../secure-browser-sdk/include/secure_browser/adblock.h#L11)

### Cách nạp

1. Module mới đọc và kiểm tra file của mình khi cấu hình thay đổi, rồi chuyển kết quả sang `vector<ResourceRule>`. Module chịu trách nhiệm diễn giải cú pháp, xác định hành động và ưu tiên. SDK nhận vector đã chuẩn bị.
2. Gọi `publishModuleRules("tracker", rules, true)`. Hàm kiểm tra tên module, chuẩn hóa domain neo, kiểm tra mẫu và thông số xác minh nếu có. Sau đó nó lấy khóa ghi, thay riêng mục `tracker` trong cấu hình mới nhất và gọi chung `publishRules()`. Cấu hình của AdBlock được mang sang snapshot kế tiếp.
3. Để cập nhật Tracker, công bố lại **toàn bộ vector** cho cùng tên. Để tắt qua hàm nội bộ hiện có, công bố vector với `isEnabled = false`. Mỗi lần gọi dựng lại chỉ mục tra cứu của tất cả module đang bật. Mỗi lần công bố có hiệu lực nguyên tử riêng, nên giữa hai lần cập nhật hai module, request có thể thấy trạng thái sau lần cập nhật đầu tiên. [Cấu hình theo module](../secure-browser-sdk/src/security_manager/rule_index.h#L32) · [Thay cấu hình và dựng chỉ mục](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L96)

Ví dụ C++ bên trong SDK, với `manager` là instance `sb::SecurityManagerAdapter` hiện có. Tên `tracker` là tên minh họa cho module mới.

```cpp
std::vector<sb::ResourceRule> rules{
    {{"scdn.eclick.vn", sb::adblock::OPT_SCRIPT | sb::adblock::OPT_THIRD_PARTY, true},
     sb::RuleAction::BLOCK, 1, {}}
};
manager.publishModuleRules("tracker", rules, true);
```

### Cách tra khi hai module cùng khớp

Với request `essential.js` ở mục 3, bảng băm lúc này có **hai entry tại cùng khóa** `scdn.eclick.vn`. Lần tra khóa đó lấy được dòng 1 của AdBlock và rule của Tracker. Vòng quét mẫu URL vẫn tìm thấy ngoại lệ dòng 2. Tên module trong mỗi entry quyết định rule đi vào nhóm nào. CEF vẫn chỉ gọi `checkResourceRequest()` một lần cho request.

| Nhóm sau khi tra | Rule khớp theo thứ tự | Quyết định trong nhóm |
| --- | --- | --- |
| `adblock` | Allow 3 cho `/essential.js`, Block 2 cho domain | Allow |
| `tracker` | Block 1 cho script third-party dưới domain | Block |

**Kết quả cuối là Block.** Ưu tiên 3 của ngoại lệ AdBlock chỉ có nghĩa trong nhóm AdBlock. Một module có kết luận Block chắc chắn đủ để hủy request. Nếu tắt Tracker rồi gửi lại cùng request, snapshot mới chỉ còn các entry AdBlock và kết quả trở về Allow. Bộ đếm công bố qua C API hiện thuộc AdBlock, nên ở ví dụ hai module, số **Allowed của AdBlock** tăng dù quyết định cuối cho CEF là Block. [Gom và xét các nhóm](../secure-browser-sdk/src/security_manager/rule_index.cpp#L137) · [Cách đếm trong manager](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L155)

### Khi dữ kiện ban đầu chưa đủ

Rule của AdBlock đều có trường `verification` rỗng. Module mới có thể gắn `RuleVerification` gồm hàm kiểm tra, thời hạn và kết quả dự phòng. Nếu một module đã chắc chắn Block, manager chốt ngay. Nếu kết quả xác minh có thể đổi quyết định cuối, manager trả `NEEDS_VERIFICATION` và lưu snapshot, URL, nhóm rule khớp cùng vị trí đang xét vào `PendingRuleEvaluation`. [Đánh giá khả năng Allow/Block của một nhóm](../secure-browser-sdk/src/security_manager/rule_index.cpp#L13) · [Ngữ cảnh được giữ](../secure-browser-sdk/src/security_manager/rule_index.h#L67)

Handler đặt việc kiểm tra vào worker và trả `RV_CONTINUE_ASYNC` khi đã lập lịch được. Chỉ request đó chờ. Kết quả `MATCH` đánh dấu rule hiện tại đã xác minh, còn `NO_MATCH` chuyển sang rule tiếp theo. Manager xét lại các nhóm trên snapshot đã giữ. Ví dụ, nếu rule Block của Tracker ở trên cần xác minh, `MATCH` dẫn đến Block, còn `NO_MATCH` để ngoại lệ AdBlock có hiệu lực và dẫn đến Allow. Khi hết hạn hoặc hàng đợi đầy, manager dùng kết quả dự phòng của rule theo cùng logic. Trên luồng I/O của CEF, handler gọi `Continue()` hoặc `Cancel()` khi có quyết định cuối và bỏ kết quả muộn nếu request đã kết thúc. [Nối tiếp đánh giá](../secure-browser-sdk/src/security_manager/security_manager_adapter.cpp#L175) · [Lập lịch và hoàn tất ở CEF](../secure-browser-sdk/src/cef_adapter/resource_verification.cpp#L49)

Điểm mở rộng trên dành cho **request tải tài nguyên**. Một tính năng như Popup Blocker cần dữ kiện của sự kiện mở cửa sổ. Khi triển khai, tính năng đó cần được nối vào callback CEF thích hợp, chẳng hạn `OnBeforePopup()` trong thiết kế của dự án. [Kiến trúc các loại sự kiện](../req.md)

## Phạm vi đã đối chiếu

Các ví dụ ở mục 2–4 đã được chạy trực tiếp với hai thư viện nội bộ AdBlock và Security Manager từ bản build của workspace. Kết quả khớp bảng cho cả trạng thái bật/tắt, ngoại lệ URL và điều kiện loại tài nguyên. Module Tracker minh họa cũng cho kết quả Block khi AdBlock cho qua. Hai request đang chờ vẫn dùng snapshot cũ sau khi tắt Tracker và cho kết quả tương ứng khi manager nhận `MATCH` hoặc `NO_MATCH`. Đường callback CEF và cơ chế worker được lần theo source. Lượt kiểm tra tài liệu này không khởi chạy Chromium.
