#include "adblock.h"

namespace sdk {

AdBlock::AdBlock(sb_sdk_t* handle) : m_handle(handle) {}

AdBlock::RuleLoadResult AdBlock::loadRules(const char* path) const {
    std::uint64_t lineError = 0;
    const auto status = sb_adblock_load_rules(m_handle, path, &lineError);
    return {status == SB_OK, lineError};
}

bool AdBlock::setEnabled(bool isEnabled) const {
    return sb_adblock_set_enabled(m_handle, isEnabled) == SB_OK;
}

std::optional<sb_adblock_stats_t> AdBlock::getStats() const {
    sb_adblock_stats_t stats{};
    if (sb_adblock_get_stats(m_handle, &stats) != SB_OK) return std::nullopt;
    return stats;
}

bool AdBlock::isRequestBlocked(const char* url, const char* initiator, sb_resource_type_t type) const {
    const sb_request_t request{url, initiator, type};
    sb_decision_t decision = SB_DECISION_ALLOW;
    const auto status = sb_adblock_check_request(m_handle, &request, &decision);
    return status == SB_OK && decision == SB_DECISION_BLOCK;
}

}
