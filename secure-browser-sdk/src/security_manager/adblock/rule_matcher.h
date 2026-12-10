#pragma once

#include "rules.h"

#include <string_view>

namespace sb::adblock {

struct WebRequest {
    std::string_view url;
    std::string_view domain;
    std::uint32_t options;
};

class AdBlockMatcher {
public:
    explicit AdBlockMatcher(const RuleStorage& storage);
    bool shouldBlock(const WebRequest& request) const;

private:
    static bool isDomainInSet(std::string_view domain, const std::unordered_set<std::string>& domains);
    static bool matchesUrlRules(const WebRequest& request, const std::vector<UrlRule>& rules);

    const RuleStorage& m_storage;
};

} // namespace sb::adblock
