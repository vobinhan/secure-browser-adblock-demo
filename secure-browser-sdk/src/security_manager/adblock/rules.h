#pragma once

#include <secure_browser_adblock/adblock.h>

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
    OPT_NONE = SB_ADBLOCK_OPT_NONE,
    OPT_SCRIPT = SB_ADBLOCK_OPT_SCRIPT,
    OPT_IMAGE = SB_ADBLOCK_OPT_IMAGE,
    OPT_STYLESHEET = SB_ADBLOCK_OPT_STYLESHEET,
    OPT_XHR = SB_ADBLOCK_OPT_XHR,
    OPT_THIRD_PARTY = SB_ADBLOCK_OPT_THIRD_PARTY,
    OPT_FIRST_PARTY = SB_ADBLOCK_OPT_FIRST_PARTY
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
