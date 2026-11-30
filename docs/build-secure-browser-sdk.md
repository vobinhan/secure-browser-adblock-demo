# Xây dựng `secure-browser-sdk` từ đầu

Hướng dẫn này dành cho người muốn **tự gõ code và kiểm tra từng phần**. Kết quả cuối cùng là SDK trong repo hiện tại: public API thuần C, phần triển khai C++17, thư viện tĩnh và động, bộ lọc AdBlock có thể reload lúc đang xử lý request.

Tạo một thư mục thực hành riêng để đi theo từng mốc. Tất cả đường dẫn file và lệnh bên dưới, trừ khi có ghi chú khác, tính từ gốc thư mục thực hành, tương ứng với `secure-browser-sdk/` trong repo. File có ghi **thay** sẽ thay nội dung của file cùng tên ở mốc trước. Các block CMake ghi **chỉnh** chỉ thay phần được chỉ định.

| Mốc | Tự viết | Kiểm tra trước khi làm tiếp |
|---|---|---|
| [0](#moc-0) | Môi trường và thư mục | Có compiler C/C++, CMake và Ninja |
| [1](#moc-1) | Public C API, handle và CMake cơ bản | Chương trình C tạo, dùng và hủy SDK |
| [2](#moc-2) | Kiểu dữ liệu AdBlock và chuẩn hóa URL | URL và hostname được tách đúng, trường hợp ngoài phạm vi bị nhận diện |
| [3](#moc-3) | RuleSet, parser, matcher và snapshot | Rule hợp lệ cho quyết định đúng, reload lỗi giữ bộ cũ |
| [4](#moc-4) | AdBlockEngine và C API tính năng | Chặn, ngoại lệ, bật/tắt và bộ đếm chạy từ một chương trình C |
| [5](#moc-5) | Bộ kiểm thử của repo | C API qua static/shared và kiểm tra nhiều luồng |
| [6](#moc-6) | CMake install/export | Project riêng tìm và liên kết được SDK đã cài |
| [7](#moc-7) | Nối vào app | Chromium áp dụng quyết định và smoke test chạy đủ ba pha |

Mã nội bộ dùng tên theo [quy tắc C++ của repo](../rule_coding/rule.md): `camelCase` cho hàm và biến cục bộ, `m_` cho member, `PascalCase` cho kiểu. Tên hàm C theo quy ước API hiện tại, ví dụ `sb_adblock_check_request`.

<a name="moc-0"></a>

## 0. Chuẩn bị môi trường

Cần compiler hỗ trợ C++17, CMake từ 3.24 và Ninja. Ví dụ trên Ubuntu:

```bash
sudo apt install build-essential cmake ninja-build

cc --version
c++ --version
cmake --version
ninja --version

mkdir secure-browser-sdk-practice
cd secure-browser-sdk-practice
mkdir -p include/secure_browser src/api src/adblock tests cmake
```

SDK build và test được riêng với compiler C/C++. Qt, CEF và X11 chỉ cần ở mốc tích hợp app. Sau lần cấu hình đầu tiên, `cmake --build` dùng lại thư mục build. Ninja sẽ chạy lại CMake nếu `CMakeLists.txt` thay đổi. Khi đổi đối số cấu hình như `CMAKE_BUILD_TYPE`, chạy lại `cmake -S ... -B ...` với giá trị mới.

<a name="moc-1"></a>

## 1. Tạo public C API và opaque handle

### 1.1. Khai báo giao diện cho caller

Bắt đầu với API nhỏ nhất có thể chạy được: tạo SDK, hủy SDK và đọc phiên bản.

- `typedef struct sb_sdk sb_sdk_t;` cho chương trình C biết tên kiểu để khai báo con trỏ. Định nghĩa đầy đủ nằm trong `src/`.
- `extern "C"` giữ tên symbol C khi file triển khai được biên dịch bằng C++.
- `SB_API` điều khiển symbol xuất của thư viện động. Trên Windows, macro phân biệt phía build DLL và phía dùng DLL.
- `sb_sdk_create(config, &handle)` trả status qua `return` và ghi handle mới qua tham số đầu ra `sb_sdk_t**`. Cấp hai cần thiết vì hàm phải thay giá trị của biến con trỏ bên caller.

**`include/secure_browser/secure_browser.h`**

<!-- checkpoint 1: include/secure_browser/secure_browser.h -->

```c
#ifndef SECURE_BROWSER_H
#define SECURE_BROWSER_H

#if defined(_WIN32) && defined(SB_SHARED)
#  if defined(SB_EXPORTS)
#    define SB_API __declspec(dllexport)
#  else
#    define SB_API __declspec(dllimport)
#  endif
#elif defined(SB_EXPORTS) && defined(__GNUC__)
#  define SB_API __attribute__((visibility("default")))
#else
#  define SB_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sb_sdk sb_sdk_t;
typedef enum {
    SB_OK = 0,
    SB_ERROR_ARGUMENT = 1,
    SB_ERROR_IO = 2,
    SB_ERROR_RULE = 3,
    SB_ERROR_INTERNAL = 4
} sb_status_t;

typedef struct {
    int enable_adblock;
} sb_sdk_config_t;

/* NULL config uses defaults (AdBlock enabled). The caller owns the handle. */
SB_API sb_status_t sb_sdk_create(const sb_sdk_config_t* config, sb_sdk_t** sdk);
/* Stop and join all callers before destroying. Accepts NULL. */
SB_API void sb_sdk_destroy(sb_sdk_t* sdk);
SB_API const char* sb_sdk_version(void);

#ifdef __cplusplus
}
#endif
#endif
```

### 1.2. Triển khai vòng đời

Dùng định nghĩa instance tạm thời dưới đây để có thể test vòng đời ngay. Ở mốc 4, thay file này bằng instance sở hữu `AdBlockEngine`.

**`src/sdk_instance.h`**

<!-- checkpoint 1: src/sdk_instance.h -->

```cpp
#pragma once

struct sb_sdk {
    explicit sb_sdk(bool isAdBlockEnabled)
        : m_isAdBlockEnabled(isAdBlockEnabled) {}

    bool m_isAdBlockEnabled;
};
```

**`src/api/sdk_api.cpp`**

<!-- checkpoint 1: src/api/sdk_api.cpp -->

```cpp
#include "secure_browser/secure_browser.h"
#include "../sdk_instance.h"

#include <memory>

sb_status_t sb_sdk_create(const sb_sdk_config_t* config, sb_sdk_t** sdk)
{
    if (!sdk) {
        return SB_ERROR_ARGUMENT;
    }
    *sdk = nullptr;
    try {
        auto instance = std::make_unique<sb_sdk>(!config || config->enable_adblock != 0);
        *sdk = instance.release();
        return SB_OK;
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

void sb_sdk_destroy(sb_sdk_t* sdk) { delete sdk; }
const char* sb_sdk_version(void) { return "1.0.0"; }
```

`std::make_unique` giữ quyền sở hữu trong lúc khởi tạo. Chỉ khi tạo thành công, `release()` mới chuyển handle sang caller. `*sdk` được đặt thành null trước khi tạo. Exception được chuyển thành `SB_ERROR_INTERNAL`. Caller dùng `sb_sdk_destroy()` khi đã dừng mọi luồng dùng handle.

### 1.3. Viết CMake và bài kiểm tra vòng đời

Hai target dùng cùng danh sách source. Test viết bằng C để kiểm tra public header và liên kết với phần triển khai C++. CMake điều phối bước liên kết với C++ runtime cho target tĩnh.

**`CMakeLists.txt`**

<!-- checkpoint 1: CMakeLists.txt -->

```cmake
cmake_minimum_required(VERSION 3.24)
project(SecureBrowserSDK VERSION 1.0.0 LANGUAGES C CXX)
include(CTest)
include(GNUInstallDirs)
find_package(Threads REQUIRED)

set(SDK_SOURCES
    src/api/sdk_api.cpp)
add_library(secure_browser_static STATIC ${SDK_SOURCES})
add_library(secure_browser_shared SHARED ${SDK_SOURCES})
foreach(target secure_browser_static secure_browser_shared)
    target_compile_features(${target} PRIVATE cxx_std_17)
    target_include_directories(${target} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(${target} PRIVATE Threads::Threads)
    set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON POSITION_INDEPENDENT_CODE ON)
endforeach()
set_target_properties(secure_browser_shared PROPERTIES OUTPUT_NAME secure_browser
    EXPORT_NAME shared VERSION ${PROJECT_VERSION} SOVERSION 1)
set_target_properties(secure_browser_static PROPERTIES OUTPUT_NAME secure_browser_static EXPORT_NAME static)
target_compile_definitions(secure_browser_shared PRIVATE SB_SHARED SB_EXPORTS INTERFACE SB_SHARED)
add_library(SecureBrowser::static ALIAS secure_browser_static)
add_library(SecureBrowser::shared ALIAS secure_browser_shared)

if(BUILD_TESTING)
    add_executable(sdk_lifecycle_checkpoint tests/lifecycle_checkpoint.c)
    target_link_libraries(sdk_lifecycle_checkpoint PRIVATE SecureBrowser::static)
    add_test(NAME sdk_lifecycle_checkpoint COMMAND sdk_lifecycle_checkpoint)
endif()
```

**`tests/lifecycle_checkpoint.c`**

<!-- checkpoint 1: tests/lifecycle_checkpoint.c -->

```c
#include "secure_browser/secure_browser.h"

#include <stdio.h>
#include <string.h>

int main(void) {
    sb_sdk_t* handle = NULL;
    if (sb_sdk_create(NULL, NULL) != SB_ERROR_ARGUMENT ||
        sb_sdk_create(NULL, &handle) != SB_OK || !handle) {
        return 1;
    }
    if (strcmp(sb_sdk_version(), "1.0.0") != 0) {
        sb_sdk_destroy(handle);
        return 1;
    }
    sb_sdk_destroy(handle);
    sb_sdk_destroy(NULL);
    puts("PASS lifecycle");
    return 0;
}
```

```bash
cmake -S . -B build-sdk -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-sdk --parallel 4
ctest --test-dir build-sdk --output-on-failure
```

**Mốc đạt:** `sdk_lifecycle_checkpoint` qua. Trên Linux, thư mục build có `libsecure_browser_static.a` và `libsecure_browser.so`. SDK ở mốc này đã có vòng đời và có thể liên kết, còn các API AdBlock sẽ được triển khai ở mốc 4.

<a name="moc-2"></a>

## 2. Khai báo AdBlock và chuẩn hóa URL

### 2.1. Định nghĩa dữ liệu đầu vào và đầu ra

Một lần kiểm tra cần URL đích và vị trí để ghi quyết định. API hiện có thêm URL nguồn và loại tài nguyên để truyền ngữ cảnh. Matcher của bản này dùng URL đích để xét rule. Các chuỗi do caller cấp được mượn trong thời gian gọi hàm.

**`include/secure_browser/adblock.h`**

<!-- checkpoint 2: include/secure_browser/adblock.h -->

```c
#ifndef SECURE_BROWSER_ADBLOCK_H
#define SECURE_BROWSER_ADBLOCK_H
#include <stdint.h>
#include "secure_browser.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { SB_DECISION_ALLOW = 0, SB_DECISION_BLOCK = 1 } sb_decision_t;
typedef enum {
    SB_RESOURCE_OTHER = 0, SB_RESOURCE_DOCUMENT, SB_RESOURCE_SUBDOCUMENT,
    SB_RESOURCE_SCRIPT, SB_RESOURCE_IMAGE, SB_RESOURCE_STYLESHEET, SB_RESOURCE_XHR
} sb_resource_type_t;

typedef struct {
    const char* url;
    const char* source_url;  /* Optional initiator. Reserved for contextual rules. */
    sb_resource_type_t resource_type;
} sb_request_t;

typedef struct { uint64_t blocked; uint64_t allowed; } sb_adblock_stats_t;

/* These operations may run concurrently with a live handle.
   Strings are borrowed for the duration of each call. Successful loading
   replaces the whole ruleset. Failed loading leaves the active rules intact.
   line_error may be NULL and is 1-based for invalid lines, zero otherwise. */
SB_API sb_status_t sb_adblock_load_rules(sb_sdk_t*, const char* path, uint64_t* line_error);
SB_API sb_status_t sb_adblock_check_request(sb_sdk_t*, const sb_request_t*, sb_decision_t*);
SB_API sb_status_t sb_adblock_set_enabled(sb_sdk_t*, int enabled);
/* Lifetime counters include explicit allows and bypassed requests.
   The two counters are read independently. */
SB_API sb_status_t sb_adblock_get_stats(sb_sdk_t*, sb_adblock_stats_t*);

#ifdef __cplusplus
}
#endif
#endif
```

### 2.2. Viết hàm phân tích URL dùng chung

Làm phần URL trước parser và matcher để cả hai dùng cùng quy tắc. Viết theo thứ tự này:

1. **`isIpv4()`.** Chia địa chỉ thành bốn octet thập phân. Kiểm tra độ dài, ký tự, giá trị từ 0 đến 255 và dạng chuẩn của từng octet.
2. **`normalizeHost()`.** Bỏ một dấu chấm cuối, đổi ASCII thành chữ thường, kiểm tra từng nhãn hostname. Tên thật dài hoặc nhãn rỗng bị từ chối. IPv4 viết khác dạng thập phân chuẩn và hostname có dạng địa chỉ số không hỗ trợ cũng bị từ chối.
3. **`parseUrl()`.** Chỉ chấp nhận `http://` và `https://`. Tách authority trước dấu `/`, `?` hoặc `#`, bỏ qua các URL có user info, kiểm tra host và port. Giá trị trả về rỗng nghĩa là URL nằm ngoài cú pháp matcher hỗ trợ.
4. **Tạo URL key khi cần.** Giữ scheme, host, port khác mặc định, path và query. Bỏ fragment của request. Với domain rule chỉ cần hostname, nên mốc sau matcher chỉ yêu cầu key khi ruleset có ngoại lệ URL.

Ví dụ `HTTPS://ADS.EXAMPLE.TEST.:443/keep.js?v=1#top` cho host `ads.example.test` và key `https://ads.example.test/keep.js?v=1`. Đường dẫn và query giữ nguyên để so khớp URL chính xác.

**`src/adblock/url.h`**

<!-- checkpoint 2: src/adblock/url.h -->

```cpp
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace sb::adblock {
struct Url {
    std::string m_host;
    std::string m_key;
};

bool isIpv4(std::string_view host);
std::optional<std::string> normalizeHost(std::string_view input);
std::optional<Url> parseUrl(std::string_view url, bool isKeyRequired);
}
```

**`src/adblock/url.cpp`**

<!-- checkpoint 2: src/adblock/url.cpp -->

```cpp
#include "url.h"

#include <algorithm>
#include <utility>

namespace sb::adblock {
namespace {
bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::string toLowerAscii(std::string_view value) {
    std::string result(value);
    for (char& c : result) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c + ('a' - 'A'));
        }
    }
    return result;
}
}

bool isIpv4(std::string_view host) {
    unsigned components = 0;
    while (!host.empty()) {
        const auto dot = host.find('.');
        const auto octet = host.substr(0, dot);
        if (octet.empty() || octet.size() > 3 ||
            (octet.size() > 1 && octet.front() == '0') ||
            !std::all_of(octet.begin(), octet.end(), isDigit)) {
            return false;
        }
        unsigned value = 0;
        for (char c : octet) {
            value = value * 10 + static_cast<unsigned>(c - '0');
        }
        if (value > 255) {
            return false;
        }
        ++components;
        if (dot == host.npos) {
            break;
        }
        host.remove_prefix(dot + 1);
    }
    return components == 4;
}

std::optional<std::string> normalizeHost(std::string_view input) {
    if (!input.empty() && input.back() == '.') {
        input.remove_suffix(1);
    }
    if (input.empty() || input.size() > 253 || input.back() == '.') {
        return std::nullopt;
    }

    auto host = toLowerAscii(input);
    const std::string_view name(host);
    auto remaining = name;
    for (;;) {
        const auto dot = remaining.find('.');
        const auto label = remaining.substr(0, dot);
        if (label.empty() || label.size() > 63 || label.front() == '-' ||
            label.back() == '-' || !std::all_of(label.begin(), label.end(), [](char c) {
                return isDigit(c) || (c >= 'a' && c <= 'z') || c == '-';
            })) {
            return std::nullopt;
        }
        if (dot == remaining.npos) {
            if (std::all_of(label.begin(), label.end(), isDigit) && !isIpv4(name)) {
                return std::nullopt;
            }
            if (label.size() >= 2 && label.substr(0, 2) == "0x" &&
                std::all_of(label.begin() + 2, label.end(), [](char c) {
                    return isDigit(c) || (c >= 'a' && c <= 'f');
                })) {
                return std::nullopt;
            }
            return host;
        }
        remaining.remove_prefix(dot + 1);
    }
}

std::optional<Url> parseUrl(std::string_view url, bool isKeyRequired) {
    if (std::any_of(url.begin(), url.end(), [](unsigned char c) {
            return c <= 32 || c == 127 || c == '\\';
        })) {
        return std::nullopt;
    }

    const auto schemeEnd = url.find("://");
    if (schemeEnd == url.npos) {
        return std::nullopt;
    }
    const auto scheme = toLowerAscii(url.substr(0, schemeEnd));
    if (scheme != "http" && scheme != "https") {
        return std::nullopt;
    }
    url.remove_prefix(schemeEnd + 3);
    const auto authorityEnd = url.find_first_of("/?#");
    auto authority = url.substr(0, authorityEnd);
    if (authority.find('@') != authority.npos) {
        return std::nullopt;
    }
    const auto colon = authority.find(':');
    auto host = normalizeHost(authority.substr(0, colon));
    if (!host) {
        return std::nullopt;
    }

    unsigned port = scheme == "https" ? 443 : 80;
    const auto defaultPort = port;
    if (colon != authority.npos) {
        const auto number = authority.substr(colon + 1);
        if (number.empty() || number.size() > 5 ||
            !std::all_of(number.begin(), number.end(), isDigit)) {
            return std::nullopt;
        }
        port = 0;
        for (char c : number) {
            port = port * 10 + static_cast<unsigned>(c - '0');
        }
        if (port > 65535) {
            return std::nullopt;
        }
    }

    Url result{std::move(*host), {}};
    if (isKeyRequired) {
        auto path = authorityEnd == url.npos ? std::string_view{} : url.substr(authorityEnd);
        path = path.substr(0, path.find('#'));
        result.m_key = scheme + "://" + result.m_host;
        if (port != defaultPort) {
            result.m_key += ":" + std::to_string(port);
        }
        if (path.empty() || path.front() != '/') {
            result.m_key += '/';
        }
        result.m_key += path;
    }
    return result;
}
}
```

**Chỉnh `CMakeLists.txt`.** Thay khối `set(SDK_SOURCES ...)` bằng danh sách sau.

<!-- checkpoint 2: @sources -->

```cmake
set(SDK_SOURCES
    src/api/sdk_api.cpp
    src/adblock/url.cpp)
```

Bài kiểm tra nhỏ sau biên dịch trực tiếp với phần URL để kiểm tra hàm nội bộ. Các hàm này không cần xuất thành API công khai.

**`tests/url_checkpoint.cpp`**

<!-- checkpoint 2: tests/url_checkpoint.cpp -->

```cpp
#include "../src/adblock/url.h"

#include <cassert>
#include <cstdio>

int main() {
    using namespace sb::adblock;

    const auto url = parseUrl("HTTPS://ADS.EXAMPLE.TEST.:443/keep.js?v=1#top", true);
    assert(url);
    assert(url->m_host == "ads.example.test");
    assert(url->m_key == "https://ads.example.test/keep.js?v=1");

    const auto hostOnly = parseUrl("http://127.0.0.2:8765/banner.js", false);
    assert(hostOnly);
    assert(hostOnly->m_host == "127.0.0.2");
    assert(hostOnly->m_key.empty());

    assert(!parseUrl("http://127.0.0.02/", true));
    assert(!parseUrl("http://ads.example.test:99999/", true));
    assert(!parseUrl("http://ads.example.test@safe.example.test/", true));
    assert(!parseUrl("http://[::1]/", true));
    assert(!parseUrl("file:///tmp/example", true));
    std::puts("PASS URL normalization");
}
```

```bash
cmake --build build-sdk --parallel 4
ctest --test-dir build-sdk --output-on-failure

c++ -std=c++17 tests/url_checkpoint.cpp src/adblock/url.cpp \
  -o build-sdk/url_checkpoint
./build-sdk/url_checkpoint
```

**Mốc đạt:** test vòng đời vẫn qua và có dòng `PASS URL normalization`. Các lệnh biên dịch test nội bộ ở mốc 2 và 3 dùng `assert`. Giữ các lệnh này ở chế độ mặc định để kiểm tra được thực thi.

<a name="moc-3"></a>

## 3. Viết parser, matcher và kho lưu rule

### 3.1. Định nghĩa RuleSet và RuleStore

- **`RuleSet`** chứa ba `unordered_set` để tra cứu theo khóa: domain chặn, domain ngoại lệ và URL ngoại lệ.
- **`RuleStore`** giữ một `shared_ptr<const RuleSet>`. Khi kiểm tra request, caller lấy một bản sao con trỏ để giữ snapshot đó sống cho đến khi xử lý xong.
- Trong C++17, dùng `std::atomic_load` và `std::atomic_store` trên `shared_ptr` để đọc và công bố snapshot. Request có thể tiếp tục đọc bản cũ trong lúc bộ rule mới được nạp.

Ban đầu, `RuleStore` có snapshot rỗng. Vì vậy request có thể được kiểm tra ngay cả trước lần nạp file đầu tiên.

**`src/adblock/rules.h`**

<!-- checkpoint 3: src/adblock/rules.h -->

```cpp
#pragma once

#include "secure_browser/adblock.h"

#include <atomic>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>

namespace sb::adblock {
struct RuleSet {
    using Keys = std::unordered_set<std::string>;

    Keys m_blockedDomains;
    Keys m_allowedDomains;
    Keys m_allowedUrls;
};

sb_status_t parseRuleFile(const char* path, uint64_t* lineError,
                         std::shared_ptr<const RuleSet>& rules);
sb_decision_t matchRequest(const RuleSet& rules, const sb_request_t& request);

class RuleStore {
public:
    std::shared_ptr<const RuleSet> getSnapshot() const noexcept {
        return std::atomic_load(&m_rules);
    }

    void publishSnapshot(std::shared_ptr<const RuleSet> rules) noexcept {
        std::atomic_store(&m_rules, std::move(rules));
    }

private:
    std::shared_ptr<const RuleSet> m_rules = std::make_shared<RuleSet>();
};
}
```

### 3.2. Viết parser file rule

Viết `trimRuleLine()` trước, rồi `addRule()`, cuối cùng mới viết hàm đọc file:

1. Bỏ khoảng trắng đầu/cuối và bỏ qua dòng trống hoặc dòng bắt đầu bằng `#`.
2. Tách loại rule và phần giá trị từ khoảng trắng đầu tiên.
3. Với `allow-url`, dùng `parseUrl(..., true)` để tạo URL key. Giá trị của rule phải hợp lệ và không chứa fragment.
4. Với `block-domain` hoặc `allow-domain`, dùng `normalizeHost()` rồi chèn vào đúng tập.
5. Mở file, tạo một `RuleSet` mới, đọc từng dòng. Xử lý UTF-8 BOM ở dòng đầu. Nếu gặp rule sai, ghi số dòng bắt đầu từ 1 và trả `SB_ERROR_RULE`. Lỗi mở hoặc đọc file trả `SB_ERROR_IO`.
6. Chỉ ghi snapshot đầu ra khi đọc và parse hết file thành công.

Parser chỉ tạo bộ rule ứng viên. Engine ở mốc 4 quyết định lúc công bố nó vào `RuleStore`.

**`src/adblock/rule_parser.cpp`**

<!-- checkpoint 3: src/adblock/rule_parser.cpp -->

```cpp
#include "rules.h"
#include "url.h"

#include <fstream>

namespace sb::adblock {
namespace {
std::string_view trimRuleLine(std::string_view line) {
    const auto start = line.find_first_not_of(" \t\r");
    if (start == line.npos) {
        return {};
    }
    return line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
}

bool addRule(RuleSet& rules, std::string_view line)
{
    line = trimRuleLine(line);
    if (line.empty() || line.front() == '#') {
        return true;
    }
    const auto split = line.find_first_of(" \t");
    const auto action = line.substr(0, split);
    if (split == line.npos) {
        return false;
    }
    const auto value = trimRuleLine(line.substr(split));
    if (action == "allow-url") {
        auto url = value.find('#') == value.npos ? parseUrl(value, true) : std::nullopt;
        if (!url) {
            return false;
        }
        rules.m_allowedUrls.insert(std::move(url->m_key));
        return true;
    }
    auto host = normalizeHost(value);
    if (!host || (action != "block-domain" && action != "allow-domain")) {
        return false;
    }
    auto& domains = action == "block-domain" ? rules.m_blockedDomains : rules.m_allowedDomains;
    domains.insert(std::move(*host));
    return true;
}
}

sb_status_t parseRuleFile(const char* path, uint64_t* lineError,
                         std::shared_ptr<const RuleSet>& rules) {
    std::ifstream file(path);
    if (!file) {
        return SB_ERROR_IO;
    }
    auto next = std::make_shared<RuleSet>();
    std::string text;
    uint64_t number = 0;
    while (std::getline(file, text)) {
        ++number;
        if (number == 1 && text.compare(0, 3, "\xEF\xBB\xBF") == 0) {
            text.erase(0, 3);
        }
        if (!addRule(*next, text)) {
            if (lineError) {
                *lineError = number;
            }
            return SB_ERROR_RULE;
        }
    }
    if (file.bad() || !file.eof()) {
        return SB_ERROR_IO;
    }
    rules = std::move(next);
    return SB_OK;
}
}
```

### 3.3. Viết matcher

Trước hết, viết `hasMatchingDomain()`. Thử khớp toàn bộ host, rồi thử các hậu tố sau dấu chấm. Ví dụ `cdn.ads.example.test` có thể khớp `ads.example.test`, còn `notads.example.test` có nhãn đầu khác nên không khớp. Với IPv4, chỉ xét địa chỉ đầy đủ.

Trong `matchRequest()`, thứ tự quyết định là:

| Điều kiện | Kết quả |
|---|---|
| URL ngoài phạm vi cú pháp hỗ trợ | `ALLOW` |
| Khớp URL ngoại lệ | `ALLOW` |
| Khớp domain ngoại lệ | `ALLOW` |
| Khớp domain chặn | `BLOCK` |
| Không khớp rule | `ALLOW` |

Ưu tiên ngoại lệ trước domain chặn để cho phép một tài nguyên cần thiết trên host đã bị chặn.

**`src/adblock/rule_matcher.cpp`**

<!-- checkpoint 3: src/adblock/rule_matcher.cpp -->

```cpp
#include "rules.h"
#include "url.h"

namespace sb::adblock {
namespace {
bool hasMatchingDomain(const RuleSet::Keys& rules, const std::string& host) {
    if (rules.count(host) != 0) {
        return true;
    }
    if (!isIpv4(host)) {
        for (auto dot = host.find('.'); dot != host.npos; dot = host.find('.', dot + 1)) {
            auto suffix = host.substr(dot + 1);
            if (!isIpv4(suffix) && rules.count(suffix) != 0) {
                return true;
            }
        }
    }
    return false;
}
}

sb_decision_t matchRequest(const RuleSet& rules, const sb_request_t& request) {
    const auto url = parseUrl(request.url, !rules.m_allowedUrls.empty());
    if (!url || rules.m_allowedUrls.count(url->m_key) != 0 ||
        hasMatchingDomain(rules.m_allowedDomains, url->m_host)) {
        return SB_DECISION_ALLOW;
    }
    return hasMatchingDomain(rules.m_blockedDomains, url->m_host) ? SB_DECISION_BLOCK : SB_DECISION_ALLOW;
}
}
```

**Chỉnh `CMakeLists.txt`.** Thay khối danh sách source bằng khối sau.

<!-- checkpoint 3: @sources -->

```cmake
set(SDK_SOURCES
    src/api/sdk_api.cpp
    src/adblock/url.cpp
    src/adblock/rule_parser.cpp
    src/adblock/rule_matcher.cpp)
```

### 3.4. Kiểm thử nội bộ trước khi nối C API

Bài sau kiểm tra parser, thứ tự chặn và tính chất của snapshot. Nó cũng chỉ ra cách engine sẽ xử lý file lỗi: chỉ công bố khi status bằng `SB_OK`.

**`tests/rule_checkpoint.cpp`**

<!-- checkpoint 3: tests/rule_checkpoint.cpp -->

```cpp
#include "../src/adblock/rules.h"

#include <cassert>
#include <cstdio>
#include <fstream>

int main() {
    using namespace sb::adblock;
    const char* const RULE_FILE = "rules-checkpoint.txt";
    const char* const INVALID_FILE = "rules-invalid-checkpoint.txt";

    std::ofstream(RULE_FILE)
        << "block-domain ads.example.test\n"
        << "allow-domain trusted.ads.example.test\n"
        << "allow-url https://ads.example.test/keep.js?v=1\n";
    std::ofstream(INVALID_FILE)
        << "allow-domain ads.example.test\n"
        << "unknown-rule ads.example.test\n";

    RuleStore store;
    const auto original = store.getSnapshot();
    std::shared_ptr<const RuleSet> next;
    uint64_t lineError = 0;
    assert(parseRuleFile(RULE_FILE, &lineError, next) == SB_OK);
    store.publishSnapshot(next);

    const sb_request_t banner{"https://cdn.ads.example.test/banner.js", nullptr,
                              SB_RESOURCE_SCRIPT};
    const sb_request_t trusted{"https://trusted.ads.example.test/a.js", nullptr,
                               SB_RESOURCE_SCRIPT};
    const sb_request_t keep{"https://ads.example.test/keep.js?v=1", nullptr,
                            SB_RESOURCE_SCRIPT};
    assert(matchRequest(*original, banner) == SB_DECISION_ALLOW);

    const auto active = store.getSnapshot();
    assert(matchRequest(*active, banner) == SB_DECISION_BLOCK);
    assert(matchRequest(*active, trusted) == SB_DECISION_ALLOW);
    assert(matchRequest(*active, keep) == SB_DECISION_ALLOW);

    std::shared_ptr<const RuleSet> failedSnapshot;
    assert(parseRuleFile(INVALID_FILE, &lineError, failedSnapshot) == SB_ERROR_RULE);
    assert(lineError == 2);
    assert(!failedSnapshot);
    assert(store.getSnapshot() == active);

    std::remove(RULE_FILE);
    std::remove(INVALID_FILE);
    std::puts("PASS parser, matcher and snapshots");
}
```

```bash
cmake --build build-sdk --parallel 4
ctest --test-dir build-sdk --output-on-failure

c++ -std=c++17 -Iinclude -pthread tests/rule_checkpoint.cpp \
  src/adblock/url.cpp src/adblock/rule_parser.cpp \
  src/adblock/rule_matcher.cpp -o build-sdk/rule_checkpoint
(cd build-sdk && ./rule_checkpoint)
```

**Mốc đạt:** có dòng `PASS parser, matcher and snapshots`. Nếu sai, có thể cô lập lỗi trước khi gọi C API: check kết quả `parseRuleFile()`, sau đó in host và URL key nếu kết quả quyết định sai.

<a name="moc-4"></a>

## 4. Nối AdBlockEngine và C API

### 4.1. Viết engine

Engine điều phối những phần đã build được:

- `loadRules()` gọi parser rồi publish snapshot chỉ khi status là `SB_OK`.
- `checkRequest()` mặc định `ALLOW`. Nếu tính năng bật, lấy snapshot và gọi matcher. Sau khi có quyết định, tăng đúng một trong hai bộ đếm.
- `setEnabled()` cập nhật cờ atomic. Tắt AdBlock bỏ qua matcher và request vẫn được tính vào `allowed`.
- `getStats()` đọc riêng hai bộ đếm atomic. Chúng là số cộng dồn theo vòng đời của instance.

Cờ và thống kê là atomic vì các thao tác có thể xảy ra trên các luồng khác nhau. `memory_order_relaxed` phù hợp cho hai bộ đếm vì chúng chỉ ghi nhận số lần đánh giá, còn việc công bố bộ rule được đồng bộ ở `RuleStore`.

**`src/adblock/engine.h`**

<!-- checkpoint 4: src/adblock/engine.h -->

```cpp
#pragma once

#include "rules.h"

#include <atomic>

namespace sb::adblock {
class AdBlockEngine {
public:
    explicit AdBlockEngine(bool isEnabled) : m_isEnabled(isEnabled) {}

    sb_status_t loadRules(const char* path, uint64_t* lineError);
    sb_decision_t checkRequest(const sb_request_t& request);
    void setEnabled(bool isEnabled) noexcept;
    sb_adblock_stats_t getStats() const noexcept;

private:
    RuleStore m_rules;
    std::atomic<bool> m_isEnabled;
    std::atomic<uint64_t> m_blockedCount{0};
    std::atomic<uint64_t> m_allowedCount{0};
};
}
```

**`src/adblock/engine.cpp`**

<!-- checkpoint 4: src/adblock/engine.cpp -->

```cpp
#include "engine.h"

namespace sb::adblock {
sb_status_t AdBlockEngine::loadRules(const char* path, uint64_t* lineError) {
    std::shared_ptr<const RuleSet> next;
    const auto status = parseRuleFile(path, lineError, next);
    if (status == SB_OK) {
        m_rules.publishSnapshot(std::move(next));
    }
    return status;
}

sb_decision_t AdBlockEngine::checkRequest(const sb_request_t& request) {
    auto decision = SB_DECISION_ALLOW;
    if (m_isEnabled.load()) {
        const auto rules = m_rules.getSnapshot();
        decision = matchRequest(*rules, request);
    }
    auto& counter = decision == SB_DECISION_BLOCK ? m_blockedCount : m_allowedCount;
    counter.fetch_add(1, std::memory_order_relaxed);
    return decision;
}

void AdBlockEngine::setEnabled(bool isEnabled) noexcept {
    m_isEnabled.store(isEnabled);
}

sb_adblock_stats_t AdBlockEngine::getStats() const noexcept {
    return {m_blockedCount.load(std::memory_order_relaxed),
            m_allowedCount.load(std::memory_order_relaxed)};
}
}
```

### 4.2. Thay định nghĩa instance tạm

**Thay toàn bộ `src/sdk_instance.h`** bằng định nghĩa dưới đây. `sb_sdk_create()` ở mốc 1 có thể giữ nguyên vì vẫn tạo `sb_sdk` với một cờ bool. Constructor mới chuyển cờ đó tới engine. Engine được hủy cùng instance nhờ destructor của các member.

**`src/sdk_instance.h`**

<!-- checkpoint 4: src/sdk_instance.h -->

```cpp
#pragma once

#include "adblock/engine.h"

// The definition of the public opaque handle is private to the SDK.
struct sb_sdk {
    explicit sb_sdk(bool isAdBlockEnabled) : m_adBlock(isAdBlockEnabled) {}

    sb::adblock::AdBlockEngine m_adBlock;
};
```

### 4.3. Triển khai lớp gọi C

Trong `adblock_api.cpp`, tách việc kiểm tra con trỏ khỏi matcher. C API ghi giá trị mặc định ra tham số đầu ra khi phù hợp, kiểm tra handle và dữ liệu, sau đó chuyển lệnh sang engine. Các thao tác có thể phát sinh exception được bọc trong `try/catch` để trả `SB_ERROR_INTERNAL`. Caller đọc status trước khi dùng quyết định.

Ví dụ `sb_adblock_check_request(..., NULL)` trả `SB_ERROR_ARGUMENT`. Một URL có chuỗi nhưng ngoài cú pháp SDK hỗ trợ có thể trả `SB_OK` với quyết định `ALLOW`. Đó là hai trường hợp test riêng.

**`src/api/adblock_api.cpp`**

<!-- checkpoint 4: src/api/adblock_api.cpp -->

```cpp
#include "secure_browser/adblock.h"
#include "../sdk_instance.h"

sb_status_t sb_adblock_load_rules(sb_sdk_t* sdk, const char* path, uint64_t* lineError) {
    if (lineError) {
        *lineError = 0;
    }
    if (!sdk || !path || !*path) {
        return SB_ERROR_ARGUMENT;
    }
    try {
        return sdk->m_adBlock.loadRules(path, lineError);
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_adblock_check_request(sb_sdk_t* sdk, const sb_request_t* request, sb_decision_t* decision) {
    if (!decision) {
        return SB_ERROR_ARGUMENT;
    }
    *decision = SB_DECISION_ALLOW;
    if (!sdk || !request || !request->url || !*request->url) {
        return SB_ERROR_ARGUMENT;
    }
    try {
        *decision = sdk->m_adBlock.checkRequest(*request);
        return SB_OK;
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_adblock_set_enabled(sb_sdk_t* sdk, int isEnabled) {
    if (!sdk) {
        return SB_ERROR_ARGUMENT;
    }
    sdk->m_adBlock.setEnabled(isEnabled != 0);
    return SB_OK;
}

sb_status_t sb_adblock_get_stats(sb_sdk_t* sdk, sb_adblock_stats_t* stats) {
    if (!sdk || !stats) {
        return SB_ERROR_ARGUMENT;
    }
    *stats = sdk->m_adBlock.getStats();
    return SB_OK;
}
```

**Chỉnh `CMakeLists.txt`.** Dùng danh sách source đầy đủ bên dưới. Hai thư viện sẽ xuất thêm các hàm `sb_adblock_*`.

<!-- checkpoint 4: @sources -->

```cmake
set(SDK_SOURCES
    src/api/sdk_api.cpp
    src/api/adblock_api.cpp
    src/adblock/engine.cpp
    src/adblock/rule_parser.cpp
    src/adblock/rule_matcher.cpp
    src/adblock/url.cpp)
```

### 4.4. Build và thử từ một chương trình C

Tạo file rule dùng riêng cho bài thực hành. Host `ads.example.test` chỉ dùng làm dữ liệu đầu vào cho SDK. Chương trình này không cần gửi HTTP hoặc có kết nối mạng.

**`practice.rules`**

<!-- checkpoint 4: practice.rules -->

```text
# Rule thực hành
block-domain ads.example.test
allow-url https://ads.example.test/keep.js?v=1
```

**`tests/adblock_checkpoint.c`**

<!-- checkpoint 4: tests/adblock_checkpoint.c -->

```c
#include "secure_browser/adblock.h"

#include <inttypes.h>
#include <stdio.h>

static int check(sb_sdk_t* sdk, const char* url, sb_decision_t expected) {
    sb_request_t request = {url, "https://example.test/", SB_RESOURCE_SCRIPT};
    sb_decision_t decision = SB_DECISION_ALLOW;
    sb_status_t status = sb_adblock_check_request(sdk, &request, &decision);
    return status == SB_OK && decision == expected;
}

int main(void) {
    sb_sdk_t* sdk = NULL;
    if (sb_sdk_create(NULL, &sdk) != SB_OK) {
        return 1;
    }

    uint64_t line = 0;
    if (sb_adblock_load_rules(sdk, "practice.rules", &line) != SB_OK) {
        fprintf(stderr, "Nạp rule lỗi. Dòng: %" PRIu64 "\n", line);
        sb_sdk_destroy(sdk);
        return 1;
    }

    const char* banner = "https://ads.example.test/banner.js";
    sb_adblock_stats_t stats = {0, 0};
    int passed = check(sdk, banner, SB_DECISION_BLOCK) &&
        check(sdk, "https://ads.example.test/keep.js?v=1", SB_DECISION_ALLOW) &&
        sb_adblock_set_enabled(sdk, 0) == SB_OK &&
        check(sdk, banner, SB_DECISION_ALLOW) &&
        sb_adblock_get_stats(sdk, &stats) == SB_OK &&
        stats.blocked == 1 && stats.allowed == 2;

    printf("blocked=%" PRIu64 " allowed=%" PRIu64 "\n", stats.blocked, stats.allowed);
    sb_sdk_destroy(sdk);
    return passed ? 0 : 1;
}
```

```bash
cmake --build build-sdk --parallel 4
ctest --test-dir build-sdk --output-on-failure

cc -std=c11 -Iinclude -c tests/adblock_checkpoint.c \
  -o build-sdk/adblock_checkpoint.o
c++ build-sdk/adblock_checkpoint.o build-sdk/libsecure_browser_static.a \
  -pthread -o build-sdk/adblock_checkpoint
./build-sdk/adblock_checkpoint
```

**Mốc đạt:** output là `blocked=1 allowed=2`. Lệnh `cc` biên dịch caller dưới dạng C. Lệnh `c++` thực hiện bước liên kết với C++ runtime mà thư viện tĩnh dùng. Nếu dùng CMake để link target như mốc 1, CMake có thể chọn trình liên kết phù hợp.

<a name="moc-5"></a>

## 5. Viết bộ kiểm thử giống repo

### 5.1. Test C API qua thư viện tĩnh và động

Dùng cùng một file C và build hai executable, mỗi executable liên kết một target SDK. Như vậy cùng bộ input kiểm tra được cả hành vi và việc xuất symbol của thư viện động. Dùng macro `REQUIRE` để test vẫn kiểm tra điều kiện ở cấu hình Release.

Các ca cần viết trước là khớp domain, subdomain, ngoại lệ domain và ngoại lệ URL. Tiếp theo kiểm tra những URL dễ bị khớp nhầm, URL sai cú pháp, địa chỉ IPv4, cổng và query. Cuối test, nạp một file có rule đầu tiên hợp lệ và rule thứ hai sai. Lần kiểm tra request sau đó phải cho quyết định theo bộ rule cũ.

**`tests/adblock_test.c`**

<!-- checkpoint 5: tests/adblock_test.c -->

```c
#include "secure_browser/adblock.h"

#include <inttypes.h>
#include <stdio.h>

#define REQUIRE(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "line %d failed: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

struct test_case {
    const char* url;
    sb_decision_t expected;
};

int main(void) {
    const char* path = "rules-c-test.txt";
    FILE* rules = fopen(path, "wb");
    REQUIRE(rules);
    fputs("\xEF\xBB\xBF# Demo rules\r\n"
          "block-domain ads.example.test\n"
          "allow-domain trusted.ads.example.test\n"
          "allow-url HTTPS://ADS.EXAMPLE.TEST.:443/keep.js?v=1\n"
          "block-domain 127.0.0.2\n", rules);
    REQUIRE(fclose(rules) == 0);

    sb_sdk_t* sdk = NULL;
    REQUIRE(sb_sdk_create(NULL, &sdk) == SB_OK && sdk);
    uint64_t line = 99;
    REQUIRE(sb_adblock_load_rules(sdk, path, &line) == SB_OK && line == 0);
    const struct test_case cases[] = {
        {"https://Ads.Example.Test/banner.js", SB_DECISION_BLOCK},
        {"https://cdn.ads.example.test./a", SB_DECISION_BLOCK},
        {"https://a.trusted.ads.example.test/a", SB_DECISION_ALLOW},
        {"https://notads.example.test/a", SB_DECISION_ALLOW},
        {"https://ads.example.test.evil.test/a", SB_DECISION_ALLOW},
        {"https://ads.example.test/keep.js?v=1#anchor", SB_DECISION_ALLOW},
        {"https://ads.example.test/keep.js?v=2", SB_DECISION_BLOCK},
        {"https://ads.example.test:444/keep.js?v=1", SB_DECISION_BLOCK},
        {"https://example.test/ads-code.js", SB_DECISION_ALLOW},
        {"http://127.0.0.2:8080/banner", SB_DECISION_BLOCK},
        {"http://127.0.0.1:8080/banner", SB_DECISION_ALLOW},
        {"http://ads.example.test@safe.example.test/", SB_DECISION_ALLOW},
        {"http://ads.example.test:99999/", SB_DECISION_ALLOW},
        {"http://ads.example.test../", SB_DECISION_ALLOW},
        {"http://[::1]/", SB_DECISION_ALLOW},
        {"file:///ads.example.test", SB_DECISION_ALLOW}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        sb_request_t request = {cases[i].url, NULL, SB_RESOURCE_SCRIPT};
        sb_decision_t decision;
        REQUIRE(sb_adblock_check_request(sdk, &request, &decision) == SB_OK);
        if (decision != cases[i].expected) {
            fprintf(stderr, "unexpected decision for %s\n", request.url);
            return 1;
        }
    }
    sb_adblock_stats_t stats = {0, 0};
    REQUIRE(sb_adblock_get_stats(sdk, &stats) == SB_OK && stats.blocked == 5 && stats.allowed == 11);
    sb_request_t ad = {"https://ads.example.test/banner.js", NULL, SB_RESOURCE_SCRIPT};
    sb_decision_t decision;
    REQUIRE(sb_adblock_set_enabled(sdk, 0) == SB_OK);
    REQUIRE(sb_adblock_check_request(sdk, &ad, &decision) == SB_OK && decision == SB_DECISION_ALLOW);
    REQUIRE(sb_adblock_set_enabled(sdk, 1) == SB_OK);

    rules = fopen(path, "wb");
    REQUIRE(rules);
    fputs("allow-domain ads.example.test\n||not-supported.example^\n", rules);
    REQUIRE(fclose(rules) == 0);
    REQUIRE(sb_adblock_load_rules(sdk, path, &line) == SB_ERROR_RULE && line == 2);
    REQUIRE(sb_adblock_check_request(sdk, &ad, &decision) == SB_OK && decision == SB_DECISION_BLOCK);
    REQUIRE(remove(path) == 0);
    REQUIRE(sb_adblock_load_rules(sdk, path, &line) == SB_ERROR_IO && line == 0);
    REQUIRE(sb_adblock_check_request(sdk, NULL, &decision) == SB_ERROR_ARGUMENT &&
            decision == SB_DECISION_ALLOW);
    sb_sdk_destroy(sdk);
    return 0;
}
```

### 5.2. Test nhiều luồng

Dùng **4 reader**, mỗi reader gọi SDK **5.000 lần**. Luồng chính đổi qua lại hai file rule và cờ bật/tắt. Trong lúc test, cả `ALLOW` lẫn `BLOCK` đều có thể đúng tùy thời điểm đọc snapshot và cờ. Sau khi join tất cả reader, kiểm tra tổng hai bộ đếm bằng **20.000**, rồi mới hủy SDK.

**`tests/concurrency_test.cpp`**

<!-- checkpoint 5: tests/concurrency_test.cpp -->

```cpp
#include "secure_browser/adblock.h"
#include <atomic>
#include <cstdio>
#include <fstream>
#include <thread>
#include <vector>

int main() {
    const char* const BLOCK_RULE_FILE = "concurrent-block.txt";
    const char* const ALLOW_RULE_FILE = "concurrent-allow.txt";
    std::ofstream(BLOCK_RULE_FILE) << "block-domain ads.example.test\n";
    std::ofstream(ALLOW_RULE_FILE) << "allow-domain example.test\n";
    sb_sdk_t* sdk = nullptr;
    if (sb_sdk_create(nullptr, &sdk) != SB_OK ||
        sb_adblock_load_rules(sdk, BLOCK_RULE_FILE, nullptr) != SB_OK) {
        sb_sdk_destroy(sdk);
        return 1;
    }
    std::atomic<bool> hasFailed{false};
    std::atomic<bool> hasStarted{false};
    constexpr int READER_COUNT = 4;
    constexpr int REQUESTS_PER_READER = 5000;
    std::vector<std::thread> workers;
    for (int i = 0; i < READER_COUNT; ++i) {
        workers.emplace_back([&] {
            while (!hasStarted.load()) {
                std::this_thread::yield();
            }
            const sb_request_t ad{"https://ads.example.test/banner.js", nullptr, SB_RESOURCE_SCRIPT};
            for (int n = 0; n < REQUESTS_PER_READER; ++n) {
                sb_decision_t decision;
                if (sb_adblock_check_request(sdk, &ad, &decision) != SB_OK ||
                    (decision != SB_DECISION_BLOCK && decision != SB_DECISION_ALLOW)) {
                    hasFailed = true;
                }
            }
        });
    }
    hasStarted = true;
    for (int i = 0; i < 500; ++i) {
        if (sb_adblock_load_rules(sdk, i % 2 == 0 ? ALLOW_RULE_FILE : BLOCK_RULE_FILE, nullptr) != SB_OK) {
            hasFailed = true;
        }
        sb_adblock_set_enabled(sdk, i % 3 != 0);
    }
    for (auto& worker : workers) {
        worker.join();
    }
    sb_adblock_stats_t stats{};
    sb_adblock_get_stats(sdk, &stats);
    sb_sdk_destroy(sdk);
    std::remove(BLOCK_RULE_FILE);
    std::remove(ALLOW_RULE_FILE);
    if (hasFailed || stats.allowed + stats.blocked != READER_COUNT * REQUESTS_PER_READER) {
        std::fputs("Concurrent checks or statistics failed\n", stderr);
        return 1;
    }
}
```

**Chỉnh `CMakeLists.txt`.** Thay khối `if(BUILD_TESTING)` ở cuối file bằng khối bên dưới. Hai test C có thư mục làm việc riêng để có thể chạy song song mà mỗi test vẫn tự ghi file rule cùng tên.

<!-- checkpoint 5: @tests -->

```cmake
if(BUILD_TESTING)
    foreach(kind static shared)
        add_executable(sdk_${kind}_test tests/adblock_test.c)
        target_link_libraries(sdk_${kind}_test PRIVATE SecureBrowser::${kind})
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-${kind}")
        add_test(NAME sdk_${kind} COMMAND sdk_${kind}_test
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-${kind}")
    endforeach()
    add_executable(sdk_concurrency_test tests/concurrency_test.cpp)
    target_compile_features(sdk_concurrency_test PRIVATE cxx_std_17)
    target_link_libraries(sdk_concurrency_test PRIVATE SecureBrowser::static Threads::Threads)
    add_test(NAME sdk_concurrency COMMAND sdk_concurrency_test)
endif()
```

```bash
cmake --build build-sdk --parallel 4
ctest --test-dir build-sdk --output-on-failure
```

**Mốc đạt:** `sdk_static`, `sdk_shared` và `sdk_concurrency` đều qua. Khi cần tách một nhóm, dùng `ctest --test-dir build-sdk -R '^sdk_concurrency$' --output-on-failure` hoặc đổi biểu thức thành tên test tĩnh hay động.

<a name="moc-6"></a>

## 6. Đóng gói SDK để project khác dùng được

### 6.1. Thêm CMake install/export

Một project khác cần cả **thư viện, public headers và thông tin CMake target**. Thêm cấu hình package để bên dùng có thể gọi `find_package(SecureBrowser 1 CONFIG REQUIRED)`.

- `BUILD_INTERFACE` dùng include path trong cây source khi build cùng project.
- `INSTALL_INTERFACE` đưa include path của package cài đặt vào target đã export.
- `install(EXPORT ... NAMESPACE SecureBrowser::)` công bố `SecureBrowser::static` và `SecureBrowser::shared` cho bên dùng.
- `SB_SHARED` đi theo target động. `SB_EXPORTS` chỉ dùng khi build thư viện để đánh dấu symbol công khai.
- `find_dependency(Threads)` trong file package nạp dependency trước khi import target.
- Cài thư mục `include/`. Các header C++ nội bộ nằm trong `src/`.

Tạo file cấu hình package rồi **thay `CMakeLists.txt` bằng bản đầy đủ** bên dưới. Danh sách source, test và hai target vẫn cùng cấu trúc ở các mốc trước.

**`cmake/SecureBrowserConfig.cmake.in`**

<!-- checkpoint 6: cmake/SecureBrowserConfig.cmake.in -->

```cmake
@PACKAGE_INIT@
include(CMakeFindDependencyMacro)
find_dependency(Threads)
include("${CMAKE_CURRENT_LIST_DIR}/SecureBrowserTargets.cmake")
```

**`CMakeLists.txt`**

<!-- checkpoint 6: CMakeLists.txt -->

```cmake
cmake_minimum_required(VERSION 3.24)
project(SecureBrowserSDK VERSION 1.0.0 LANGUAGES C CXX)
include(CTest)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(Threads REQUIRED)

set(SDK_SOURCES
    src/api/sdk_api.cpp
    src/api/adblock_api.cpp
    src/adblock/engine.cpp
    src/adblock/rule_parser.cpp
    src/adblock/rule_matcher.cpp
    src/adblock/url.cpp)
add_library(secure_browser_static STATIC ${SDK_SOURCES})
add_library(secure_browser_shared SHARED ${SDK_SOURCES})
foreach(target secure_browser_static secure_browser_shared)
    target_compile_features(${target} PRIVATE cxx_std_17)
    target_include_directories(${target} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(${target} PRIVATE Threads::Threads)
    set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON POSITION_INDEPENDENT_CODE ON)
endforeach()
set_target_properties(secure_browser_shared PROPERTIES OUTPUT_NAME secure_browser
    EXPORT_NAME shared VERSION ${PROJECT_VERSION} SOVERSION 1)
set_target_properties(secure_browser_static PROPERTIES OUTPUT_NAME secure_browser_static EXPORT_NAME static)
target_compile_definitions(secure_browser_shared PRIVATE SB_SHARED SB_EXPORTS INTERFACE SB_SHARED)
add_library(SecureBrowser::static ALIAS secure_browser_static)
add_library(SecureBrowser::shared ALIAS secure_browser_shared)

install(TARGETS secure_browser_static secure_browser_shared EXPORT SecureBrowserTargets)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT SecureBrowserTargets NAMESPACE SecureBrowser::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser)
configure_package_config_file(cmake/SecureBrowserConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser)
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfigVersion.cmake"
    COMPATIBILITY SameMajorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/SecureBrowserConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SecureBrowser)

if(BUILD_TESTING)
    foreach(kind static shared)
        add_executable(sdk_${kind}_test tests/adblock_test.c)
        target_link_libraries(sdk_${kind}_test PRIVATE SecureBrowser::${kind})
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-${kind}")
        add_test(NAME sdk_${kind} COMMAND sdk_${kind}_test
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-${kind}")
    endforeach()
    add_executable(sdk_concurrency_test tests/concurrency_test.cpp)
    target_compile_features(sdk_concurrency_test PRIVATE cxx_std_17)
    target_link_libraries(sdk_concurrency_test PRIVATE SecureBrowser::static Threads::Threads)
    add_test(NAME sdk_concurrency COMMAND sdk_concurrency_test)
endif()
```

```bash
cmake --build build-sdk --parallel 4
ctest --test-dir build-sdk --output-on-failure
cmake --install build-sdk --prefix "$PWD/stage"

nm -D --defined-only build-sdk/libsecure_browser.so | grep ' sb_'
```

Trên Linux, lệnh `nm` phải thấy ba hàm `sb_sdk_*` và bốn hàm `sb_adblock_*`. Package trong `stage/` có thư viện, headers và file cấu hình CMake. Lệnh cài dùng thư mục thực hành làm prefix, nên không cần cài SDK vào thư mục hệ thống.

### 6.2. Test package đã cài từ project C riêng

Tạo hai file sau. Project này chỉ gọi API công khai trong `main.c`. CMake bật cả ngôn ngữ C và C++ để chọn trình liên kết phù hợp cho thư viện tĩnh.

```bash
mkdir -p examples/consumer
```

**`examples/consumer/CMakeLists.txt`**

<!-- checkpoint 6: examples/consumer/CMakeLists.txt -->

```cmake
cmake_minimum_required(VERSION 3.24)
project(SdkConsumer LANGUAGES C CXX)

find_package(SecureBrowser 1 CONFIG REQUIRED)
enable_testing()

foreach(kind IN ITEMS static shared)
    add_executable(consumer_${kind} main.c)
    target_link_libraries(consumer_${kind} PRIVATE SecureBrowser::${kind})
    add_test(NAME consumer_${kind} COMMAND consumer_${kind})
endforeach()
```

**`examples/consumer/main.c`**

<!-- checkpoint 6: examples/consumer/main.c -->

```c
#include "secure_browser/adblock.h"

#include <stdio.h>

int main(void) {
    sb_sdk_t* sdk = NULL;
    if (sb_sdk_create(NULL, &sdk) != SB_OK) {
        return 1;
    }

    sb_adblock_stats_t stats = {0, 0};
    sb_status_t status = sb_adblock_get_stats(sdk, &stats);
    printf("SDK %s\n", sb_sdk_version());
    sb_sdk_destroy(sdk);
    return status == SB_OK && stats.blocked == 0 && stats.allowed == 0 ? 0 : 1;
}
```

```bash
cmake -S examples/consumer -B build-consumer -G Ninja \
  -DCMAKE_PREFIX_PATH="$PWD/stage"
cmake --build build-consumer --parallel 4
ctest --test-dir build-consumer --output-on-failure
```

**Mốc đạt:** `consumer_static` và `consumer_shared` đều qua. Từ đây bạn đã có package SDK mà một app khác có thể tìm qua `CMAKE_PREFIX_PATH`.

<a name="moc-7"></a>

## 7. Nối SDK với app CEF hiện tại

Mốc này dùng **repo demo hiện tại**, nơi đã có mã Qt/CEF và script tải CEF. App sử dụng SDK đã cài qua hai bước chính:

1. Trong `runBrowser()`, gọi `sb_sdk_create()` và nạp rule. App sở hữu handle bằng `unique_ptr` với `sb_sdk_destroy` làm deleter.
2. Trong `OnBeforeResourceLoad()`, adapter chuyển thông tin CEF thành `sb_request_t`, hỏi SDK, rồi áp dụng quyết định. App đóng CEF trước khi hủy handle để các callback còn đang chạy có thể hoàn tất. [Vòng đời trong app](../secure-browser-app/src/main.cpp#L250) · [Request adapter](../secure-browser-app/src/cef_request_adapter.cpp#L31)

Từ gốc repo demo, dùng đường dẫn tuyệt đối tới thư mục `stage` của bài thực hành:

```bash
SDK_STAGE="/duong/dan/tuyet/doi/secure-browser-sdk-practice/stage"
CEF_ROOT="$(./scripts/fetch-cef-linux64.sh)"

cmake -S secure-browser-app -B build-app-with-sdk-guide -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCEF_ROOT="$CEF_ROOT" \
  -DCMAKE_PREFIX_PATH="$SDK_STAGE"
cmake --build build-app-with-sdk-guide --parallel 4

xvfb-run -a python3 secure-browser-app/demo/smoke_test.py \
  build-app-with-sdk-guide/bin/secure_browser_demo
```

Smoke test tự bật fixture ở cổng `8765`. Nếu đang chạy server demo thủ công, dừng server đó trước. Bài tích hợp đạt khi có ba dòng `PASS` với bộ đếm chặn **1 → 1 → 2**, còn script có ngoại lệ vẫn tải được cả ba pha. Xem [hướng dẫn dựng app](build-secure-browser-app.md) để đi sâu vào Qt và CEF.

## Khoanh vùng lỗi khi tự gõ code

| Hiện tượng | Kiểm tra trước |
|---|---|
| Compiler C báo lỗi khi include header | Header công khai chỉ dùng khai báo tương thích C. Kiểm tra cặp `#ifdef __cplusplus` quanh `extern "C"`. |
| Link báo thiếu `sb_sdk_create` hoặc `sb_adblock_*` | Kiểm tra file `.cpp` đã vào `SDK_SOURCES`, header được include trước định nghĩa và target động có `SB_EXPORTS`. |
| Link tĩnh báo thiếu symbol C++ runtime | Dùng CMake target đã export hoặc biên dịch file C bằng `cc` rồi liên kết bằng `c++` như mốc 4. |
| Rule đúng theo dự đoán nhưng request vẫn `ALLOW` | Kiểm tra cờ bật/tắt, status và dòng lỗi khi nạp, URL đích, ngoại lệ và hostname đã chuẩn hóa. |
| Rule reload lỗi làm đổi hành vi đang chạy | Kiểm tra `publishSnapshot()` chỉ nằm trong nhánh `SB_OK`. |
| Đếm sai trong bài nhiều luồng | Kiểm tra mỗi request thành công chỉ tăng một bộ đếm và các luồng đã join trước khi đối chiếu tổng. |
| App tìm không thấy SDK đã cài | Trỏ `CMAKE_PREFIX_PATH` tới thư mục prefix `stage` và kiểm tra package có file `SecureBrowserConfig.cmake`. |

Để đối chiếu với source, đọc theo hai luồng. **Nạp rule** đi từ C API → engine → parser → store. **Đánh giá request** đi từ C API → engine → snapshot → matcher → URL helpers. Có thể mở [LLD nạp rule](architecture/sdk/rule-loading.puml) và [LLD đánh giá request](architecture/sdk/request-matching.puml) để theo dõi thứ tự gọi hàm.
