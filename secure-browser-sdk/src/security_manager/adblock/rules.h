#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sb::adblock {

enum class RuleType {
    BLOCK_DOMAIN,
    EXCEPTION_DOMAIN,
    URL_PATTERN,
    CSS_HIDING
};

enum ResourceOption : std::uint32_t {
    OPT_NONE = 0,
    OPT_SCRIPT = 1u << 0,
    OPT_IMAGE = 1u << 1,
    OPT_STYLESHEET = 1u << 2,
    OPT_XHR = 1u << 3,
    OPT_THIRD_PARTY = 1u << 4,
    OPT_FIRST_PARTY = 1u << 5
};

struct ParsedRule {
    RuleType type;
    std::string pattern;
    std::vector<std::string> targetDomains;
    std::uint32_t options = OPT_NONE;
    bool isException = false;
    bool isDomainAnchor = false;
};

struct UrlRule {
    std::string pattern;
    std::uint32_t options;
    bool isDomainAnchor;
};

struct RuleStorage {
    std::unordered_set<std::string> blockedDomains;
    std::unordered_set<std::string> exceptionDomains;
    std::vector<UrlRule> urlBlockRules;
    std::vector<UrlRule> urlExceptionRules;
    std::unordered_map<std::string, std::vector<std::string>> cssHidingRules;
    std::vector<std::string> globalCssRules;
    std::uint64_t acceptedLines = 0;
    std::uint64_t ignoredLines = 0;
};

} // namespace sb::adblock
