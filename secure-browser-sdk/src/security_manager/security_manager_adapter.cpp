#include "security_manager_adapter.h"
#include "adblock/rule_matcher.h"

#include <cstdint>

namespace sb {
namespace {

std::uint32_t toAdBlockResourceOption(ResourceType type)
{
    switch (type) {
    case ResourceType::SCRIPT:
        return adblock::OPT_SCRIPT;
    case ResourceType::IMAGE:
        return adblock::OPT_IMAGE;
    case ResourceType::STYLESHEET:
        return adblock::OPT_STYLESHEET;
    case ResourceType::XHR:
        return adblock::OPT_XHR;
    case ResourceType::OTHER:
        return adblock::OPT_NONE;
    }
    return adblock::OPT_NONE;
}

std::uint32_t toAdBlockPartyOption(RequestParty party)
{
    switch (party) {
    case RequestParty::FIRST_PARTY:
        return adblock::OPT_FIRST_PARTY;
    case RequestParty::THIRD_PARTY:
        return adblock::OPT_THIRD_PARTY;
    case RequestParty::UNKNOWN:
        return adblock::OPT_NONE;
    }
    return adblock::OPT_NONE;
}

} // namespace

adblock::LoadResult SecurityManagerAdapter::loadAdBlockRules(const std::filesystem::path& path)
{
    return m_adBlockRules.loadFromFile(path);
}

adblock::LoadResult SecurityManagerAdapter::loadAdBlockRules(std::istream& rules)
{
    return m_adBlockRules.loadFromStream(rules);
}

void SecurityManagerAdapter::setAdBlockEnabled(bool isEnabled)
{
    m_isAdBlockEnabled.store(isEnabled);
}

bool SecurityManagerAdapter::hasEnabledResourcePolicies() const
{
    return m_isAdBlockEnabled.load();
}

std::uint64_t SecurityManagerAdapter::getBlockedRequestCount() const
{
    return m_blockedRequestCount.load(std::memory_order_relaxed);
}

std::uint64_t SecurityManagerAdapter::getAllowedRequestCount() const
{
    return m_allowedRequestCount.load(std::memory_order_relaxed);
}

void SecurityManagerAdapter::recordAllowedRequest() const
{
    m_allowedRequestCount.fetch_add(1, std::memory_order_relaxed);
}

ResourceDecision SecurityManagerAdapter::checkResourceRequest(const ResourceRequest& request) const
{
    if (m_isAdBlockEnabled.load() && request.url) {
        const std::uint32_t options =
            toAdBlockResourceOption(request.type) | toAdBlockPartyOption(request.party);
        const auto snapshot = m_adBlockRules.getStorage();
        const adblock::AdBlockMatcher matcher(*snapshot);
        if (matcher.shouldBlock(request.url, options)) {
            m_blockedRequestCount.fetch_add(1, std::memory_order_relaxed);
            return ResourceDecision::BLOCK;
        }
    }

    recordAllowedRequest();
    return ResourceDecision::ALLOW;
}

} // namespace sb
