#pragma once

#include "rules.h"

#include <string_view>

namespace sb::adblock {

class AdBlockMatcher {
public:
    explicit AdBlockMatcher(const RuleStorage& storage);
    bool shouldBlock(std::string_view url, std::uint32_t options) const;

private:
    const RuleStorage& m_storage;
};

} // namespace sb::adblock
