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
