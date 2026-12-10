#include "secure_browser/adblock.h"
#include "sdk_core/sdk_instance.h"

sb_status_t sb_sdk_adblock_load_rules(sb_sdk_t* sdk, const char* path)
{
    if (!sdk) {
        return SB_ERROR_ARGUMENT;
    }
    switch (sdk->m_security->loadAdBlockRulesFromFile(path)) {
        case SB_ADBLOCK_OK: return SB_OK;
        case SB_ADBLOCK_ERROR_ARGUMENT:
        case SB_ADBLOCK_ERROR_RULE: return SB_ERROR_ARGUMENT;
        case SB_ADBLOCK_ERROR_IO: return SB_ERROR_IO;
        case SB_ADBLOCK_ERROR_INTERNAL: return SB_ERROR_INTERNAL;
    }
    return SB_ERROR_INTERNAL;
}

sb_status_t sb_sdk_adblock_set_enabled(sb_sdk_t* sdk, int enabled)
{
    if (!sdk || (enabled != 0 && enabled != 1)) {
        return SB_ERROR_ARGUMENT;
    }
    sdk->m_security->setAdBlockEnabled(enabled == 1);
    return SB_OK;
}

sb_status_t sb_sdk_adblock_get_stats(const sb_sdk_t* sdk, sb_sdk_adblock_stats_t* stats)
{
    if (!sdk || !stats) {
        return SB_ERROR_ARGUMENT;
    }
    stats->blocked_requests = sdk->m_security->getBlockedRequestCount();
    stats->enabled = sdk->m_security->hasEnabledResourcePolicies();
    return SB_OK;
}

sb_status_t sb_sdk_adblock_get_request_stats(const sb_sdk_t* sdk, sb_sdk_adblock_request_stats_t* stats)
{
    if (!sdk || !stats) {
        return SB_ERROR_ARGUMENT;
    }
    stats->blocked_requests = sdk->m_security->getBlockedRequestCount();
    stats->allowed_requests = sdk->m_security->getAllowedRequestCount();
    stats->enabled = sdk->m_security->hasEnabledResourcePolicies();
    return SB_OK;
}
