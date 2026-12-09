#pragma once

#include "secure_browser/adblock.h"

#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace sb::adblock {
struct RuleSet {
    using Keys = std::unordered_set<std::string>;

    Keys m_blockedDomains;
    Keys m_allowedDomains;
    Keys m_allowedUrls;
    // Sorted, with duplicate and covered prefixes removed during parsing.
    std::vector<std::string> m_blockedUrlPrefixes;
};

sb_status_t parseRuleFile(const char* path, uint64_t* lineError,
                         std::shared_ptr<const RuleSet>& rules);
sb_decision_t matchRequest(const RuleSet& rules, std::string_view targetUrl);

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
