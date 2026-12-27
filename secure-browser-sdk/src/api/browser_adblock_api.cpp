#include "secure_browser/adblock.h"
#include "sdk_core/sdk_instance.h"

#include <filesystem>
#include <string>
#include <string_view>

sb_status_t sb_sdk_adblock_load_rules(sb_sdk_t* sdk, const char* path)
{
    if (!sdk || !path || !*path) {
        return SB_ERROR_ARGUMENT;
    }
    try {
        const std::string_view pathText(path);
        const std::filesystem::path rulePath(std::u8string(pathText.begin(), pathText.end()));
        switch (sdk->m_security->loadAdBlockRules(rulePath)) {
            case sb::adblock::LoadResult::OK: return SB_OK;
            case sb::adblock::LoadResult::INVALID_TEXT: return SB_ERROR_ARGUMENT;
            case sb::adblock::LoadResult::IO_ERROR: return SB_ERROR_IO;
        }
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
    return SB_ERROR_INTERNAL;
}

sb_status_t sb_sdk_adblock_set_enabled(sb_sdk_t* sdk, int enabled)
{
    if (!sdk || (enabled != 0 && enabled != 1)) {
        return SB_ERROR_ARGUMENT;
    }
    try {
        sdk->m_security->setAdBlockEnabled(enabled == 1);
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
    return SB_OK;
}

sb_status_t sb_sdk_adblock_get_stats(const sb_sdk_t* sdk, sb_sdk_adblock_stats_t* stats)
{
    if (!sdk || !stats) {
        return SB_ERROR_ARGUMENT;
    }
    stats->blocked_requests = sdk->m_security->getBlockedRequestCount();
    stats->enabled = sdk->m_security->isAdBlockEnabled();
    return SB_OK;
}

sb_status_t sb_sdk_adblock_get_request_stats(const sb_sdk_t* sdk, sb_sdk_adblock_request_stats_t* stats)
{
    if (!sdk || !stats) {
        return SB_ERROR_ARGUMENT;
    }
    stats->blocked_requests = sdk->m_security->getBlockedRequestCount();
    stats->allowed_requests = sdk->m_security->getAllowedRequestCount();
    stats->enabled = sdk->m_security->isAdBlockEnabled();
    return SB_OK;
}
