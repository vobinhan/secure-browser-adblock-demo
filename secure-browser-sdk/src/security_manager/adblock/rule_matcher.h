#pragma once

#include "rules.h"

#include <string_view>

namespace sb::adblock {

bool hasParentDomains(std::string_view domain);
bool matchesUrlRule(std::string_view url, std::string_view domain, std::uint32_t options, const UrlRule& rule);

class AdBlockMatcher {
public:
    explicit AdBlockMatcher(const RuleStorage& storage);
    bool shouldBlock(std::string_view url, std::uint32_t options) const;

private:
    const RuleStorage& m_storage;
};

} // namespace sb::adblock
