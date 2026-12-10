# AdBlock

Module này thực hiện **Load Rule** và **đánh giá request** theo [adblock.md](../../../../adblock.md). CMake build thư viện độc lập với CEF, Qt và bản SDK browser. Dữ liệu được nạp từ file cục bộ hoặc bộ nhớ do caller cung cấp.

## Luồng nạp rule

1. C API kiểm tra tham số. `AdBlockLoader` đọc nguồn theo từng dòng.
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

Các option hỗ trợ gồm `script`, `image`, `stylesheet`, `xmlhttprequest`, `third-party` và `~third-party`. Rule URL dùng mẫu chuỗi con hoặc hostname với option. Wildcard, regex dạng `/regex/`, anchor kết hợp đường dẫn và option chưa hỗ trợ được tính vào `ignored_lines`, cùng với dòng trống, metadata, CSS exception, extended CSS và CSS có domain phủ định. CSS selector được lưu cho bước xử lý giao diện.

## Luồng đánh giá request

1. `sb_adblock_evaluate_request()` nhận URL HTTP(S) và bitmask tài nguyên do caller cung cấp. SDK lấy hostname từ URL, chuẩn hóa chữ thường và bỏ dấu chấm cuối. Hostname dùng ASCII hoặc Punycode. URL có userinfo và địa chỉ IPv6 nằm ngoài phạm vi API này.
2. C API giữ một snapshot trong suốt lần đánh giá. `AdBlockMatcher::shouldBlock()` xét theo thứ tự **ngoại lệ domain → ngoại lệ URL → chặn domain → chặn URL**. Nếu không khớp rule nào, kết quả là `SB_ADBLOCK_ALLOW`.
3. Domain khớp trực tiếp hoặc qua ranh giới nhãn của subdomain. URL pattern chuỗi con phân biệt hoa thường và bỏ qua fragment sau `#`. Rule có option chỉ khớp khi request có đủ tất cả bit của rule. Caller có thể bỏ bit khi chưa biết loại tài nguyên hoặc ngữ cảnh first-party/third-party.
4. C API trả trạng thái xử lý và ghi quyết định `SB_ADBLOCK_ALLOW` hoặc `SB_ADBLOCK_BLOCK`. Bước áp dụng quyết định vào luồng mạng sẽ nằm ở callback CEF khi tích hợp.

```c
/* adblock là handle đã nạp rule ||cdn.example.com^$image. */
sb_adblock_decision_t decision;
sb_adblock_status_t status = sb_adblock_evaluate_request(
    adblock, "https://img.cdn.example.com/banner.png",
    SB_ADBLOCK_OPT_IMAGE, &decision);
/* Kết quả là SB_ADBLOCK_OK và SB_ADBLOCK_BLOCK. */
```

## Build thư viện

Chạy từ thư mục gốc repo với CMake 3.24 trở lên, Ninja và compiler C++17.

```bash
cmake -S secure-browser-sdk/src/security_manager/adblock -B build/adblock-module -G Ninja
cmake --build build/adblock-module --parallel
```

Mỗi cấu hình sinh một thư viện. Mặc định, CMake tạo `libsecure_browser_adblock.a` trên Linux. Để build thư viện động, dùng `-DBUILD_SHARED_LIBS=ON` và một thư mục build riêng. Dự án gọi module qua `add_subdirectory()` rồi link target `secure_browser_adblock`. Khi tích hợp thêm policy, đặt `CMakeLists.txt` cùng source của policy đó và khai báo một target thư viện riêng.

## Build và chạy test

Configure trực tiếp thư mục `tests/` để build chương trình kiểm thử với thư viện AdBlock.

```bash
cmake -S secure-browser-sdk/src/security_manager/adblock/tests -B build/adblock-tests -G Ninja
cmake --build build/adblock-tests --parallel
ctest --test-dir build/adblock-tests --output-on-failure
```

Bản mặc định chạy test C API và test loader C++. Khi cấu hình test với `-DBUILD_SHARED_LIBS=ON`, CTest chạy test qua public C API của thư viện động.

Kiểm tra file EasyList đã lưu cùng repo bằng executable C API.

```bash
./build/adblock-tests/adblock_c_api_test \
  secure-browser-sdk/src/security_manager/adblock/tests/sample.rules \
  secure-browser-client-qt/rules/easylist.rules
```

## C API

| Hàm | Trách nhiệm |
| --- | --- |
| `sb_adblock_create()` | Tạo handle với kho rule rỗng |
| `sb_adblock_load_file()` | Nạp file cục bộ do caller chọn |
| `sb_adblock_load_text()` | Nạp văn bản từ bộ nhớ |
| `sb_adblock_get_rule_counts()` | Sao chép số liệu từ một snapshot |
| `sb_adblock_evaluate_request()` | Đánh giá URL HTTP(S) và trả quyết định cho phép hoặc chặn |
| `sb_adblock_destroy()` | Hủy handle sau khi các luồng gọi API đã dừng |

`accepted_lines` đếm số dòng được phân loại thành rule, kể cả dòng domain trùng. Các bộ đếm domain đếm số domain duy nhất trong từng nhóm. `css_domains` đếm số domain có selector. Toàn bộ trạng thái C++ nằm sau opaque handle. Client dùng `#include <secure_browser_adblock/adblock.h>` và link target `secure_browser_adblock`. [Public C header](../../../include/secure_browser_adblock/adblock.h)
