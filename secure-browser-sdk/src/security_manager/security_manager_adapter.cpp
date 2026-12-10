#include "security_manager_adapter.h"

#include <cstdint>
#include <stdexcept>

namespace sb {
namespace {

std::uint32_t toAdBlockResourceOption(ResourceType type)
{
    switch (type) {
    case ResourceType::SCRIPT:
        return SB_ADBLOCK_OPT_SCRIPT;
    case ResourceType::IMAGE:
        return SB_ADBLOCK_OPT_IMAGE;
    case ResourceType::STYLESHEET:
        return SB_ADBLOCK_OPT_STYLESHEET;
    case ResourceType::XHR:
        return SB_ADBLOCK_OPT_XHR;
    case ResourceType::OTHER:
        return SB_ADBLOCK_OPT_NONE;
    }
    return SB_ADBLOCK_OPT_NONE;
}

std::uint32_t toAdBlockPartyOption(RequestParty party)
{
    switch (party) {
    case RequestParty::FIRST_PARTY:
        return SB_ADBLOCK_OPT_FIRST_PARTY;
    case RequestParty::THIRD_PARTY:
        return SB_ADBLOCK_OPT_THIRD_PARTY;
    case RequestParty::UNKNOWN:
        return SB_ADBLOCK_OPT_NONE;
    }
    return SB_ADBLOCK_OPT_NONE;
}

} // namespace

SecurityManagerAdapter::SecurityManagerAdapter()
{
    sb_adblock_t* handle = nullptr;
    if (sb_adblock_create(&handle) != SB_ADBLOCK_OK) {
        throw std::runtime_error("Failed to create the AdBlock module");
    }
    m_adBlock.reset(handle);
}

sb_adblock_status_t SecurityManagerAdapter::loadAdBlockRulesFromFile(const char* path)
{
    return sb_adblock_load_file(m_adBlock.get(), path);
}

sb_adblock_status_t SecurityManagerAdapter::loadAdBlockRulesFromText(std::string_view rules)
{
    return sb_adblock_load_text(m_adBlock.get(), rules.data(), rules.size());
}

sb_adblock_status_t SecurityManagerAdapter::getAdBlockRuleCounts(sb_adblock_rule_counts_t& counts) const
{
    return sb_adblock_get_rule_counts(m_adBlock.get(), &counts);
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
    if (m_isAdBlockEnabled.load()) {
        const std::uint32_t options =
            toAdBlockResourceOption(request.type) | toAdBlockPartyOption(request.party);
        sb_adblock_decision_t decision = SB_ADBLOCK_ALLOW;
        const auto status = sb_adblock_evaluate_request(m_adBlock.get(), request.url, options, &decision);
        if (status == SB_ADBLOCK_OK && decision == SB_ADBLOCK_BLOCK) {
            m_blockedRequestCount.fetch_add(1, std::memory_order_relaxed);
            return ResourceDecision::BLOCK;
        }
    }

    recordAllowedRequest();
    return ResourceDecision::ALLOW;
}

} // namespace sb
