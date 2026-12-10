#include <secure_browser_adblock/adblock.h>

#include "rule_loader.h"
#include "rule_matcher.h"
#include "url.h"

#include <sstream>
#include <string>
#include <string_view>

struct sb_adblock {
    sb::adblock::AdBlockLoader m_loader;
};

namespace {

bool hasValidRequestOptions(std::uint32_t options)
{
    constexpr std::uint32_t PARTY_OPTIONS = SB_ADBLOCK_OPT_FIRST_PARTY | SB_ADBLOCK_OPT_THIRD_PARTY;
    constexpr std::uint32_t KNOWN_OPTIONS = PARTY_OPTIONS | SB_ADBLOCK_OPT_SCRIPT |
        SB_ADBLOCK_OPT_IMAGE | SB_ADBLOCK_OPT_STYLESHEET | SB_ADBLOCK_OPT_XHR;
    return (options & ~KNOWN_OPTIONS) == 0 && (options & PARTY_OPTIONS) != PARTY_OPTIONS;
}

sb_adblock_status_t translateStatus(sb::adblock::LoadResult result)
{
    switch (result) {
    case sb::adblock::LoadResult::OK:
        return SB_ADBLOCK_OK;
    case sb::adblock::LoadResult::IO_ERROR:
        return SB_ADBLOCK_ERROR_IO;
    case sb::adblock::LoadResult::INVALID_TEXT:
        return SB_ADBLOCK_ERROR_RULE;
    }
    return SB_ADBLOCK_ERROR_INTERNAL;
}

} // namespace

sb_adblock_status_t sb_adblock_create(sb_adblock_t** adblock)
{
    if (!adblock) {
        return SB_ADBLOCK_ERROR_ARGUMENT;
    }
    *adblock = nullptr;
    try {
        *adblock = new sb_adblock_t;
        return SB_ADBLOCK_OK;
    } catch (...) {
        return SB_ADBLOCK_ERROR_INTERNAL;
    }
}

void sb_adblock_destroy(sb_adblock_t* adblock)
{
    delete adblock;
}

sb_adblock_status_t sb_adblock_load_file(sb_adblock_t* adblock, const char* path)
{
    if (!adblock || !path || !*path) {
        return SB_ADBLOCK_ERROR_ARGUMENT;
    }
    try {
        return translateStatus(adblock->m_loader.loadFromFile(std::filesystem::u8path(path)));
    } catch (...) {
        return SB_ADBLOCK_ERROR_INTERNAL;
    }
}

sb_adblock_status_t sb_adblock_load_text(sb_adblock_t* adblock, const char* text, std::size_t size)
{
    if (!adblock || (!text && size != 0)) {
        return SB_ADBLOCK_ERROR_ARGUMENT;
    }
    try {
        if (!text) {
            text = "";
        }
        std::istringstream stream(std::string(text, size));
        return translateStatus(adblock->m_loader.loadFromStream(stream));
    } catch (...) {
        return SB_ADBLOCK_ERROR_INTERNAL;
    }
}

sb_adblock_status_t sb_adblock_get_rule_counts(const sb_adblock_t* adblock,
                                             sb_adblock_rule_counts_t* counts)
{
    if (!adblock || !counts) {
        return SB_ADBLOCK_ERROR_ARGUMENT;
    }
    const auto storage = adblock->m_loader.getStorage();
    *counts = {
        storage->acceptedLines,
        storage->ignoredLines,
        storage->blockedDomains.size(),
        storage->exceptionDomains.size(),
        storage->urlBlockRules.size(),
        storage->urlExceptionRules.size(),
        storage->cssHidingRules.size(),
        storage->globalCssRules.size()
    };
    return SB_ADBLOCK_OK;
}

sb_adblock_status_t sb_adblock_evaluate_request(const sb_adblock_t* adblock,
                                              const char* url, std::uint32_t options,
                                              sb_adblock_decision_t* decision_out)
{
    if (!decision_out) {
        return SB_ADBLOCK_ERROR_ARGUMENT;
    }
    *decision_out = SB_ADBLOCK_ALLOW;
    if (!adblock || !url || !hasValidRequestOptions(options)) {
        return SB_ADBLOCK_ERROR_ARGUMENT;
    }
    try {
        const std::string_view urlText(url);
        const auto requestUrl = urlText.substr(0, urlText.find('#'));
        const auto host = sb::adblock::getHttpHost(requestUrl);
        if (!host) {
            return SB_ADBLOCK_ERROR_ARGUMENT;
        }
        const auto snapshot = adblock->m_loader.getStorage();
        const sb::adblock::AdBlockMatcher matcher(*snapshot);
        if (matcher.shouldBlock({requestUrl, *host, options})) {
            *decision_out = SB_ADBLOCK_BLOCK;
        }
        return SB_ADBLOCK_OK;
    } catch (...) {
        return SB_ADBLOCK_ERROR_INTERNAL;
    }
}
