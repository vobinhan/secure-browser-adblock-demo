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
    const bool isUrlPrefix = action == "block-url-prefix";
    if (action == "allow-url" || isUrlPrefix) {
        if (isUrlPrefix && (value.empty() || value.back() != '/' || value.find('?') != value.npos)) {
            return false;
        }
        auto url = value.find('#') == value.npos ? parseUrl(value, true) : std::nullopt;
        if (!url) {
            return false;
        }
        if (isUrlPrefix) {
            rules.m_blockedUrlPrefixes.push_back(std::move(url->m_key));
        } else {
            rules.m_allowedUrls.insert(std::move(url->m_key));
        }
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
