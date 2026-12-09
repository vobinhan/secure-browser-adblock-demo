#include "secure_browser/adblock.h"
#include "../sdk_instance.h"

sb_status_t sb_adblock_load_rules(sb_sdk_t* sdk, const char* path, uint64_t* lineError) {
    if (lineError) {
        *lineError = 0;
    }
    if (!sdk || !path || !*path) {
        return SB_ERROR_ARGUMENT;
    }
    try {
        return sdk->m_security.getAdBlock().loadRules(path, lineError);
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_adblock_load_custom_rules(sb_sdk_t* sdk, const char* path, uint64_t* lineError) {
    return sb_adblock_load_rules(sdk, path, lineError);
}

sb_status_t sb_adblock_check_request(sb_sdk_t* sdk, const sb_request_t* request, sb_decision_t* decision) {
    if (!decision) {
        return SB_ERROR_ARGUMENT;
    }
    *decision = SB_DECISION_ALLOW;
    if (!sdk || !request || !request->url || !*request->url) {
        return SB_ERROR_ARGUMENT;
    }
    try {
        *decision = sdk->m_security.getAdBlock().checkRequest(request->url);
        return SB_OK;
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_adblock_set_enabled(sb_sdk_t* sdk, int isEnabled) {
    if (!sdk) {
        return SB_ERROR_ARGUMENT;
    }
    sdk->m_security.getAdBlock().setEnabled(isEnabled != 0);
    return SB_OK;
}

sb_status_t sb_adblock_get_stats(sb_sdk_t* sdk, sb_adblock_stats_t* stats) {
    if (!sdk || !stats) {
        return SB_ERROR_ARGUMENT;
    }
    *stats = sdk->m_security.getAdBlock().getStats();
    return SB_OK;
}
