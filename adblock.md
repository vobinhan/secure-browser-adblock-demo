# AdBlock Engine: Load Rule & Chặn Request (C++17)

Tài liệu mô tả thiết kế và triển khai module nạp rule (EasyList) và module chặn request `AdBlockMatcher`.

---

## 1. Load Rule

### 1.1 Phân loại rule

Mục đích: tối ưu bộ nhớ và tốc độ cho mỗi lần duyệt.

| Loại rule | Cú pháp | Cách xử lý / lưu trữ |
|---|---|---|
| Comment / metadata | `!` hoặc `[Adblock...]` | Bỏ qua |
| Domain blocking | `\|\|example.com` | Lưu vào `unordered_set` (tra cứu O(1)) |
| Exception (Whitelist) | `@@\|\|example.com` | Lưu vào danh sách ngoại lệ riêng |
| Element hiding (CSS) | `example.com##.ads` | Lưu vào map theo domain để inject CSS ẩn phần tử |
| URL pattern / substring | Các chuỗi còn lại (vd: `/ads/banner_`) | Danh sách pattern (có thể nâng cấp lên Trie / Aho-Corasick / Regex) |

### 1.2 Thiết kế tối ưu

- **`std::string_view`** (`substr`, `remove_prefix`): đọc và cắt chuỗi nhanh, không cần cấp phát hay copy.
- **`.reserve()` cho container**: giảm cấp phát lại bộ nhớ và re-hashing liên tục khi đọc các bộ rule lớn như EasyList (~70.000+ dòng).
- **Bitmask** cho option tài nguyên: kiểm tra nhanh bằng phép AND.
- **`shrink_to_fit()`** sau khi nạp xong để trả lại RAM thừa.

### 1.3 Luồng xử lý

```text
                  [ File Rule: easylist.txt ]
                               │
                               ▼
                 ┌───────────────────────────┐
                 │  IAdBlockLoader::load()   │
                 │ (reserve() cho Set/Vec)   │
                 └─────────────┬─────────────┘
                               │ Đọc từng dòng (std::getline)
                               ▼
                 ┌───────────────────────────┐
                 │  IRuleParser::parseLine() │
                 │  - trimWhitespace()       │
                 └─────────────┬─────────────┘
                               │
                    ┌──────────┴──────────┐
                    ▼ (Đúng)              ▼ (Sai)
          [ Dòng trống / '!' / '[' ]  [ Chứa "##" ? ]
                    │                     │
                    ▼             ┌───────┴───────┐
             (Bỏ qua / Skip)      ▼ (Có)          ▼ (Không)
                         ┌────────────────┐ ┌──────────────────────┐
                         │ parseCssRule() │ │ Tách option sau '$'  │
                         └────────┬───────┘ │ parseOptions()       │
                                  │         └──────────┬───────────┘
                                  │         ┌──────────┴───────────┐
                                  │         ▼ (Bắt đầu "@@")       ▼ (Thường)
                                  │  [isException = true]   [isException = false]
                                  │         └──────────┬───────────┘
                                  │                    ▼
                                  │         ┌──────────────────────┐
                                  │         │ parseNetworkRule()   │
                                  │         │ (kiểm tra "||", "^") │
                                  │         └──────────┬───────────┘
                                  └─────────┬──────────┘
                                            ▼
                              [ Struct: ParsedRule hoàn chỉnh ]
                                            │
                                            ▼
                            ┌───────────────────────────────┐
                            │ IAdBlockLoader::dispatchRule()│
                            │ (phân loại vào RuleStorage)   │
                            └───────────────┬───────────────┘
                                            │
       ┌──────────────────┬─────────────────┼─────────────────┬──────────────────┐
       ▼                  ▼                 ▼                 ▼                  ▼
 blockedDomains    exceptionDomains    urlBlockRules     cssHidingRules     globalCssRules
 (unordered_set)   (unordered_set)       (vector)        (unordered_map)       (vector)
       └──────────────────┴─────────────────┼─────────────────┴──────────────────┘
                                            ▼ (Hết file)
                            ┌───────────────────────────────┐
                            │  IAdBlockLoader::finalize()   │
                            │  - Thu gọn RAM thừa           │
                            │  - Đóng gói dữ liệu           │
                            └───────────────┬───────────────┘
                                            ▼
              KẾT QUẢ: đối tượng RuleStorage trên RAM
              - Tra cứu domain: O(1)
              - Tra cứu CSS theo trang: O(1)
              - Đã loại bỏ comment/rác, sẵn sàng chặn
```

### 1.4 Kiểu dữ liệu lõi

```cpp
#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <cstdint>

// Phân loại hành động của rule
enum class RuleType : uint8_t {
    INVALID_OR_COMMENT, // Dòng trống, comment (!), header ([...])
    BLOCK_DOMAIN,       // Chặn tên miền: ||example.com^
    EXCEPTION_DOMAIN,   // Ngoại lệ tên miền: @@||example.com^
    URL_PATTERN,        // Chặn theo chuỗi/regex URL: /ads/banner_
    CSS_HIDING          // Ẩn phần tử giao diện: example.com##.ads
};

// Cờ tùy chọn tài nguyên (bitmask, kiểm tra nhanh bằng AND)
enum ResourceOption : uint32_t {
    OPT_NONE        = 0,
    OPT_SCRIPT      = 1 << 0, // $script
    OPT_IMAGE       = 1 << 1, // $image
    OPT_STYLESHEET  = 1 << 2, // $stylesheet
    OPT_XHR         = 1 << 3, // $xmlhttprequest
    OPT_THIRD_PARTY = 1 << 4, // $third-party
    OPT_FIRST_PARTY = 1 << 5  // $~third-party
};

// Cấu trúc trung gian sau khi tách 1 dòng raw text
struct ParsedRule {
    RuleType type = RuleType::INVALID_OR_COMMENT;
    std::string pattern;          // Tên miền, chuỗi URL hoặc CSS selector
    std::string targetDomain;     // Chỉ dùng cho CSS_HIDING (domain áp dụng)
    uint32_t options = OPT_NONE;  // Tổ hợp bitmask ResourceOption
    bool isException = false;     // Rule bắt đầu bằng @@
};

// Kho lưu trữ tổng hợp sau khi nạp xong
struct RuleStorage {
    // O(1): chặn toàn bộ domain & subdomain
    std::unordered_set<std::string> blockedDomains;

    // O(1): danh sách trắng, ưu tiên cao nhất
    std::unordered_set<std::string> exceptionDomains;

    // Substring/pattern matching (có thể nâng cấp lên Trie / Aho-Corasick)
    std::vector<ParsedRule> urlBlockRules;
    std::vector<ParsedRule> urlExceptionRules;

    // Domain -> danh sách CSS selector cần inject để ẩn quảng cáo
    std::unordered_map<std::string, std::vector<std::string>> cssHidingRules;

    // CSS áp dụng chung cho mọi trang (không chỉ định domain)
    std::vector<std::string> globalCssRules;
};
```

### 1.5 Interface

```cpp
// Định nghĩa các bước phân tích cú pháp (Parsing)
class IRuleParser {
public:
    virtual ~IRuleParser() = default;

    // Hàm điều phối chính: 1 dòng thô -> ParsedRule hoàn chỉnh
    virtual ParsedRule parseLine(std::string_view rawLine) const = 0;

protected:
    // Các hàm xử lý thành phần nhỏ
    virtual std::string_view trimWhitespace(std::string_view str) const = 0;
    virtual bool isIgnorable(std::string_view line) const = 0;
    virtual uint32_t parseOptions(std::string_view& line) const = 0;
    virtual ParsedRule parseCssRule(std::string_view line) const = 0;
    virtual ParsedRule parseNetworkRule(std::string_view line,
                                        bool isException,
                                        uint32_t options) const = 0;
};

// Định nghĩa luồng nạp dữ liệu vào hệ thống (Loading)
class IAdBlockLoader {
public:
    virtual ~IAdBlockLoader() = default;

    // 1. Nạp từ file văn bản (EasyList.txt)
    virtual bool loadFromFile(const std::string& filePath) = 0;

    // 2. Nạp từ stream trên RAM (tải từ API/Network)
    virtual bool loadFromStream(std::istream& inputStream) = 0;

    // 3. Phân phối rule đã parse vào đúng container trong RuleStorage
    virtual void dispatchRule(ParsedRule&& rule) = 0;

    // 4. Tối ưu bộ nhớ sau khi nạp xong (shrink_to_fit, build Trie...)
    virtual void finalize() = 0;

    // 5. Truy xuất kho dữ liệu cho module chặn mạng
    virtual const RuleStorage& getStorage() const = 0;
};
```

### 1.6 Triển khai `BasicRuleParser` (C++17)

```cpp
#include <string>
#include <string_view>
#include <cstdint>

class BasicRuleParser : public IRuleParser {
private:
    // Thay thế starts_with của C++20
    static bool startsWith(std::string_view str, std::string_view prefix) {
        return str.size() >= prefix.size() && str.compare(0, prefix.size(), prefix) == 0;
    }

    // Thay thế ends_with (ký tự đơn) của C++20
    static bool endsWith(std::string_view str, char suffix) {
        return !str.empty() && str.back() == suffix;
    }

public:
    ParsedRule parseLine(std::string_view rawLine) const override {
        std::string_view line = trimWhitespace(rawLine);

        if (isIgnorable(line)) {
            return ParsedRule{};
        }

        if (line.find("##") != std::string_view::npos) {
            return parseCssRule(line);
        }

        bool isException = false;
        if (startsWith(line, "@@")) {
            isException = true;
            line.remove_prefix(2);
        }

        uint32_t options = parseOptions(line);
        return parseNetworkRule(line, isException, options);
    }

protected:
    std::string_view trimWhitespace(std::string_view str) const override {
        size_t first = str.find_first_not_of(" \t\r\n");
        if (first == std::string_view::npos) return "";
        size_t last = str.find_last_not_of(" \t\r\n");
        return str.substr(first, last - first + 1);
    }

    bool isIgnorable(std::string_view line) const override {
        if (line.empty()) return true;
        if (line[0] == '!' || line[0] == '[') return true;
        // Bỏ qua CSS exception (#@#) và extended CSS (#?#)
        if (line.find("#@#") != std::string_view::npos ||
            line.find("#?#") != std::string_view::npos) {
            return true;
        }
        return false;
    }

    uint32_t parseOptions(std::string_view& line) const override {
        size_t dollarPos = line.find_last_of('$');
        if (dollarPos == std::string_view::npos) {
            return OPT_NONE;
        }

        std::string_view optStr = line.substr(dollarPos + 1);
        line = line.substr(0, dollarPos);

        uint32_t flags = OPT_NONE;
        while (!optStr.empty()) {
            size_t commaPos = optStr.find(',');
            std::string_view token = (commaPos == std::string_view::npos)
                                     ? optStr
                                     : optStr.substr(0, commaPos);

            if (token == "script")              flags |= OPT_SCRIPT;
            else if (token == "image")          flags |= OPT_IMAGE;
            else if (token == "stylesheet")     flags |= OPT_STYLESHEET;
            else if (token == "xmlhttprequest") flags |= OPT_XHR;
            else if (token == "third-party")    flags |= OPT_THIRD_PARTY;
            else if (token == "~third-party")   flags |= OPT_FIRST_PARTY;

            if (commaPos == std::string_view::npos) break;
            optStr.remove_prefix(commaPos + 1);
        }
        return flags;
    }

    ParsedRule parseCssRule(std::string_view line) const override {
        ParsedRule rule;
        size_t sepPos = line.find("##");

        std::string_view domainPart   = line.substr(0, sepPos);
        std::string_view selectorPart = line.substr(sepPos + 2);

        if (selectorPart.empty()) {
            return rule;
        }

        rule.type         = RuleType::CSS_HIDING;
        rule.targetDomain = std::string(domainPart);
        rule.pattern      = std::string(selectorPart);
        return rule;
    }

    ParsedRule parseNetworkRule(std::string_view line,
                                bool isException,
                                uint32_t options) const override {
        ParsedRule rule;
        if (line.empty()) return rule;

        rule.isException = isException;
        rule.options     = options;

        if (startsWith(line, "||")) {
            std::string_view cleanDomain = line.substr(2);
            if (endsWith(cleanDomain, '^')) {
                cleanDomain.remove_suffix(1);
            }

            bool isPureDomain = (options == OPT_NONE) &&
                                (cleanDomain.find('/') == std::string_view::npos) &&
                                (cleanDomain.find('*') == std::string_view::npos);

            if (isPureDomain && !cleanDomain.empty()) {
                rule.type    = isException ? RuleType::EXCEPTION_DOMAIN
                                           : RuleType::BLOCK_DOMAIN;
                rule.pattern = std::string(cleanDomain);
                return rule;
            }
        }

        rule.type    = RuleType::URL_PATTERN;
        rule.pattern = std::string(line);
        return rule;
    }
};
```

### 1.7 Triển khai `AdBlockLoader` (C++17)

```cpp
#include <iostream>
#include <fstream>
#include <memory>

class AdBlockLoader : public IAdBlockLoader {
private:
    std::unique_ptr<IRuleParser> parser;
    RuleStorage storage;

public:
    explicit AdBlockLoader(std::unique_ptr<IRuleParser> ruleParser)
        : parser(std::move(ruleParser)) {}

    bool loadFromFile(const std::string& filePath) override {
        std::ifstream file(filePath);
        if (!file.is_open()) {
            std::cerr << "[Error] Khong the mo file: " << filePath << "\n";
            return false;
        }
        return loadFromStream(file);
    }

    bool loadFromStream(std::istream& inputStream) override {
        if (!parser) return false;

        storage.blockedDomains.reserve(50000);
        storage.urlBlockRules.reserve(20000);

        std::string rawLine;
        while (std::getline(inputStream, rawLine)) {
            ParsedRule parsed = parser->parseLine(rawLine);
            if (parsed.type != RuleType::INVALID_OR_COMMENT) {
                dispatchRule(std::move(parsed));
            }
        }

        finalize();
        return true;
    }

    void dispatchRule(ParsedRule&& rule) override {
        switch (rule.type) {
            case RuleType::BLOCK_DOMAIN:
                storage.blockedDomains.insert(std::move(rule.pattern));
                break;

            case RuleType::EXCEPTION_DOMAIN:
                storage.exceptionDomains.insert(std::move(rule.pattern));
                break;

            case RuleType::URL_PATTERN:
                if (rule.isException) {
                    storage.urlExceptionRules.push_back(std::move(rule));
                } else {
                    storage.urlBlockRules.push_back(std::move(rule));
                }
                break;

            case RuleType::CSS_HIDING:
                if (rule.targetDomain.empty()) {
                    storage.globalCssRules.push_back(std::move(rule.pattern));
                } else {
                    // Một rule có thể áp dụng cho nhiều domain, ngăn cách bằng dấu ','
                    std::string_view domains(rule.targetDomain);
                    while (!domains.empty()) {
                        size_t comma = domains.find(',');
                        std::string_view singleDomain =
                            (comma == std::string_view::npos) ? domains
                                                              : domains.substr(0, comma);

                        storage.cssHidingRules[std::string(singleDomain)]
                               .push_back(rule.pattern);

                        if (comma == std::string_view::npos) break;
                        domains.remove_prefix(comma + 1);
                    }
                }
                break;

            case RuleType::INVALID_OR_COMMENT:
            default:
                break;
        }
    }

    void finalize() override {
        storage.urlBlockRules.shrink_to_fit();
        storage.urlExceptionRules.shrink_to_fit();
        storage.globalCssRules.shrink_to_fit();
    }

    const RuleStorage& getStorage() const override {
        return storage;
    }
};
```

### 1.8 Chương trình kiểm thử nạp rule

```cpp
#include <sstream>

int main() {
    auto parser = std::make_unique<BasicRuleParser>();
    AdBlockLoader loader(std::move(parser));

    std::stringstream mockEasyList(R"(
! Title: EasyList C++17 Demo
[Adblock Plus 2.0]
||doubleclick.net^
||example.com^
@@||example.com^
/banner/ads_popup.js$script,third-party
@@/banner/safe_script.js$script
vnexpress.net,dantri.com.vn##.ads-container
##.global-popup-banner
)");

    if (loader.loadFromStream(mockEasyList)) {
        const RuleStorage& db = loader.getStorage();
        std::cout << "=== KET QUA NAP RULE (C++17) ===\n";
        std::cout << "1. Blocked Domains   : " << db.blockedDomains.size()   << "\n";
        std::cout << "2. Exception Domains : " << db.exceptionDomains.size() << "\n";
        std::cout << "3. URL Block Rules   : " << db.urlBlockRules.size()    << "\n";
        std::cout << "4. URL Whitelist     : " << db.urlExceptionRules.size()<< "\n";
        std::cout << "5. CSS theo Domain   : " << db.cssHidingRules.size()   << " domains\n";
        std::cout << "6. Global CSS Rules  : " << db.globalCssRules.size()   << "\n";
    }
    return 0;
}
```

---

## 2. Chặn Request: `AdBlockMatcher`

Module chuyên biệt với hàm cốt lõi `shouldBlock()`.

### 2.1 Thứ tự ưu tiên kiểm tra

Một request đi qua bộ lọc theo 4 tầng, từ nhanh đến chậm, từ ngoại lệ (whitelist) đến chặn (blacklist):

```text
[ Request: URL + Domain + Loại tài nguyên (Script/Image...) ]
                             │
                             ▼
   1. Có trong exceptionDomains (Whitelist Domain)? ──(Có)──► CHO QUA (false)
                             │ (Không)
                             ▼
   2. Khớp urlExceptionRules (Whitelist URL)? ────────(Có)──► CHO QUA (false)
                             │ (Không)
                             ▼
   3. Domain/Subdomain có trong blockedDomains? ──────(Có)──► CHẶN NGAY (true)
                             │ (Không)
                             ▼
   4. Khớp urlBlockRules + điều kiện bitmask? ────────(Có)──► CHẶN NGAY (true)
                             │ (Không)
                             ▼
                      CHO QUA (false)
```

### 2.2 Cài đặt

```cpp
// Đóng gói thông tin 1 HTTP request từ trình duyệt
struct WebRequest {
    std::string_view url;      // VD: "https://ads.doubleclick.net/x.js"
    std::string_view domain;   // VD: "ads.doubleclick.net"
    uint32_t resourceType;     // VD: OPT_SCRIPT | OPT_THIRD_PARTY
};

class AdBlockMatcher {
private:
    const RuleStorage& storage;

    // Kiểm tra điều kiện bitmask của 1 rule
    bool matchOptions(uint32_t ruleOptions, uint32_t reqOptions) const {
        // Rule không yêu cầu điều kiện ($...) -> luôn khớp
        if (ruleOptions == OPT_NONE) return true;

        // Mọi bit rule yêu cầu phải có trong request
        return (ruleOptions & reqOptions) == ruleOptions;
    }

    // Kiểm tra domain và các cấp domain cha (a.b.com -> b.com -> com)
    bool isDomainInSet(std::string_view domain,
                       const std::unordered_set<std::string>& domainSet) const {
        std::string_view current = domain;
        while (!current.empty()) {
            // C++17: dùng find() != end() thay cho contains() của C++20
            if (domainSet.find(std::string(current)) != domainSet.end()) {
                return true;
            }
            size_t dotPos = current.find('.');
            if (dotPos == std::string_view::npos) break;
            current.remove_prefix(dotPos + 1);
        }
        return false;
    }

public:
    // Nhận tham chiếu const tới kho dữ liệu đã nạp (không copy RAM)
    explicit AdBlockMatcher(const RuleStorage& ruleStorage)
        : storage(ruleStorage) {}

    // HÀM CHÍNH: true = CHẶN, false = CHO QUA
    bool shouldBlock(const WebRequest& req) const {
        // Bước 1: Whitelist domain (ưu tiên cao nhất)
        if (isDomainInSet(req.domain, storage.exceptionDomains)) {
            return false;
        }

        // Bước 2: Whitelist URL pattern
        for (const auto& rule : storage.urlExceptionRules) {
            if (matchOptions(rule.options, req.resourceType) &&
                req.url.find(rule.pattern) != std::string_view::npos) {
                return false;
            }
        }

        // Bước 3: Blacklist domain (O(1) cho mỗi cấp)
        if (isDomainInSet(req.domain, storage.blockedDomains)) {
            return true;
        }

        // Bước 4: Blacklist URL pattern + bitmask options
        for (const auto& rule : storage.urlBlockRules) {
            if (matchOptions(rule.options, req.resourceType) &&
                req.url.find(rule.pattern) != std::string_view::npos) {
                return true;
            }
        }

        return false; // Không khớp rule nào -> cho phép tải
    }

    // Lấy chuỗi CSS để inject vào trang.
    // Gọi khi trình duyệt bắt đầu tải HTML (OnLoadStart / DOMContentLoaded).
    std::string getCssSelectors(std::string_view domain) const {
        std::vector<std::string_view> matchedSelectors;

        // 1. Global CSS rules (áp dụng cho mọi trang)
        matchedSelectors.reserve(storage.globalCssRules.size() + 32);
        for (const auto& globalSel : storage.globalCssRules) {
            matchedSelectors.emplace_back(globalSel);
        }

        // 2. CSS rules theo domain và các cấp domain cha
        std::string_view currentDomain = domain;
        while (!currentDomain.empty()) {
            auto it = storage.cssHidingRules.find(std::string(currentDomain));
            if (it != storage.cssHidingRules.end()) {
                for (const auto& domainSel : it->second) {
                    matchedSelectors.emplace_back(domainSel);
                }
            }

            size_t dotPos = currentDomain.find('.');
            if (dotPos == std::string_view::npos) break;
            currentDomain.remove_prefix(dotPos + 1);
        }

        if (matchedSelectors.empty()) {
            return "";
        }

        // 3. Đóng gói thành CSS hoàn chỉnh:
        //    ".ads-box, #banner-top { display: none !important; }"
        std::string cssOutput;
        cssOutput.reserve(matchedSelectors.size() * 25 + 32);

        for (size_t i = 0; i < matchedSelectors.size(); ++i) {
            if (i > 0) cssOutput += ", ";
            cssOutput.append(matchedSelectors[i].data(), matchedSelectors[i].size());
        }

        cssOutput += " { display: none !important; }";
        return cssOutput;
    }
};
```

### 2.3 Chương trình kiểm thử

```cpp
int main() {
    // 1. Nạp rule
    auto parser = std::make_unique<BasicRuleParser>();
    AdBlockLoader loader(std::move(parser));
    loader.loadFromFile("easylist.txt");

    // 2. Khởi tạo matcher từ kho dữ liệu đã nạp
    AdBlockMatcher matcher(loader.getStorage());

    // 3. Kiểm tra khi có request mạng
    WebRequest req1{
        "https://sub.doubleclick.net/ad.js",  // full URL
        "sub.doubleclick.net",                // domain
        OPT_SCRIPT | OPT_THIRD_PARTY          // loại request
    };

    if (matcher.shouldBlock(req1)) {
        std::cout << "[BLOCKED] Da chan: " << req1.url << "\n";
        // Hủy request mạng tại đây...
    } else {
        std::cout << "[ALLOWED] Cho phep: " << req1.url << "\n";
        // Tiếp tục tải dữ liệu...
    }

    return 0;
}
```

---