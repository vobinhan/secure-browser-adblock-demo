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

sb_decision_t AdBlockEngine::checkRequest(std::string_view targetUrl) {
    auto decision = SB_DECISION_ALLOW;
    if (m_isEnabled.load()) {
        const auto rules = m_rules.getSnapshot();
        decision = matchRequest(*rules, targetUrl);
    }
    if (decision == SB_DECISION_BLOCK) {
        m_blockedCount.fetch_add(1, std::memory_order_relaxed);
    } else {
        m_allowedCount.fetch_add(1, std::memory_order_relaxed);
    }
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
