# AdBlock

Module C++ nội bộ thực hiện **nạp rule** và **đánh giá request** theo [adblock.md](../../../../adblock.md). SDK browser ghép object của module vào hai thư viện SDK và công bố các hàm AdBlock của browser qua [header C](../../../include/secure_browser/adblock.h).

## Luồng nạp rule

1. C API browser kiểm tra đường dẫn. `SecurityManagerAdapter` yêu cầu `AdBlockLoader` đọc file cục bộ theo từng dòng.
2. `BasicRuleParser::parseLine()` nhận `std::string_view`. Parser nhận diện rule domain, ngoại lệ, URL pattern và CSS. Các option tài nguyên và ngữ cảnh first-party hoặc third-party được lưu bằng bitmask.
3. `AdBlockLoader::dispatchRule()` phân phối rule vào một `RuleStorage` mới. Hai nhóm domain dùng `unordered_set`, hai nhóm URL dùng vector. CSS được lưu theo domain hoặc trong danh sách selector toàn cục.
4. Sau khi đọc hết nguồn thành công, loader công bố một snapshot bất biến. Người đọc đang giữ snapshot cũ tiếp tục dùng snapshot đó. Lỗi đọc file hoặc byte NUL giữ lại bộ rule trước. Lần nạp thành công với dữ liệu rỗng tạo một bộ rule rỗng.

| Dữ liệu đầu vào | Dữ liệu lưu |
| --- | --- |
| `\|\|ads.example.com^` | Domain chặn. Dấu `^` có thể lược bỏ đối với rule domain thuần. |
| `@@\|\|safe.example.com^` | Domain ngoại lệ |
| `/ads/banner$script,third-party` | URL pattern chặn và cờ `script`, `third-party` |
| `\|\|cdn.example.com^$image` | Rule URL khớp hostname hoặc subdomain với cờ `image` |
| `@@/ads/keep$image` | URL pattern ngoại lệ và cờ `image` |
| `example.com,example.net##.ads` | Selector `.ads` cho từng domain |
| `##.global-ad` | Selector toàn cục |
| `block-domain ads.example.com`, `allow-domain safe.example.com` | Rule domain của file đã lưu từ v1 |

Các option hỗ trợ gồm `script`, `image`, `stylesheet`, `xmlhttprequest`, `third-party` và `~third-party`. Rule URL dùng mẫu chuỗi con hoặc hostname với option. Wildcard, regex dạng `/regex/`, anchor kết hợp đường dẫn và option chưa hỗ trợ được tính vào `ignoredLines`, cùng với dòng trống, metadata, CSS exception, extended CSS và CSS có domain phủ định. CSS selector được lưu cho bước xử lý giao diện.

## Luồng đánh giá request

1. Callback CEF cung cấp URL, loại tài nguyên và ngữ cảnh của request cho `SecurityManagerAdapter`. Khi AdBlock bật, manager giữ một snapshot và tạo `AdBlockMatcher` để đánh giá.
2. `AdBlockMatcher::shouldBlock()` bỏ fragment sau `#`, lấy hostname HTTP(S), chuẩn hóa chữ thường rồi bỏ dấu chấm cuối. Hostname dùng ASCII hoặc Punycode. Request có URL ngoài phạm vi matcher đi theo luồng cho phép.
3. Matcher xét theo thứ tự **ngoại lệ domain → ngoại lệ URL → chặn domain → chặn URL**. Domain khớp trực tiếp hoặc qua ranh giới nhãn của subdomain. URL pattern chuỗi con phân biệt hoa thường. Rule có option cần đủ các bit tương ứng của request.
4. Manager ghi nhận kết quả. Callback CEF trả `RV_CANCEL` cho request bị chặn và `RV_CONTINUE` cho request được phép.

## Build thư viện

Chạy từ thư mục gốc repo với CMake 3.24 trở lên, Ninja và compiler C++17.

```bash
cmake -S secure-browser-sdk/src/security_manager/adblock -B build/adblock-module -G Ninja
cmake --build build/adblock-module --parallel
```

CMake tạo `libsecure_browser_adblock.a` làm archive nội bộ cho development và test. Ứng dụng tích hợp dùng gói SDK browser đã cài.

## Build và chạy test

Configure trực tiếp thư mục `tests/` để build chương trình kiểm thử với thư viện AdBlock.

```bash
cmake -S secure-browser-sdk/src/security_manager/adblock/tests -B build/adblock-tests -G Ninja
cmake --build build/adblock-tests --parallel
ctest --test-dir build/adblock-tests --output-on-failure
```

CTest chạy test matcher và test loader, gồm kiểm tra snapshot khi nạp và đọc đồng thời.

Kiểm tra file EasyList đã lưu cùng repo bằng test matcher.

```bash
./build/adblock-tests/adblock_rule_matcher_test \
  secure-browser-sdk/src/security_manager/adblock/tests/sample.rules \
  secure-browser-client-qt/rules/easylist.rules
```
