#include "adblock.h"
#include "secure_browser/adblock.h"

namespace sdk {
namespace {

sb_resource_type_t toSdkResourceType(AdBlock::ResourceType type) {
    using enum AdBlock::ResourceType;
    switch (type) {
        case OTHER: return SB_RESOURCE_OTHER;
        case DOCUMENT: return SB_RESOURCE_DOCUMENT;
        case SUBDOCUMENT: return SB_RESOURCE_SUBDOCUMENT;
        case SCRIPT: return SB_RESOURCE_SCRIPT;
        case IMAGE: return SB_RESOURCE_IMAGE;
        case STYLESHEET: return SB_RESOURCE_STYLESHEET;
        case XHR: return SB_RESOURCE_XHR;
    }
    return SB_RESOURCE_OTHER;
}

}

AdBlock::AdBlock(sb_sdk* handle) : m_handle(handle) {}

AdBlock::RuleLoadResult AdBlock::loadRules(const char* path) const {
    std::uint64_t lineError = 0;
    const auto status = sb_adblock_load_rules(m_handle, path, &lineError);
    return {status == SB_OK, lineError};
}

void AdBlock::setEnabled(bool isEnabled) const {
    sb_adblock_set_enabled(m_handle, isEnabled);
}

std::uint64_t AdBlock::getBlockedCount() const {
    sb_adblock_stats_t stats{};
    sb_adblock_get_stats(m_handle, &stats);
    return stats.blocked;
}

bool AdBlock::isRequestBlocked(const char* url, const char* initiator, ResourceType type) const {
    const sb_request_t request{url, initiator, toSdkResourceType(type)};
    sb_decision_t decision = SB_DECISION_ALLOW;
    return sb_adblock_check_request(m_handle, &request, &decision) == SB_OK &&
           decision == SB_DECISION_BLOCK;
}

}
