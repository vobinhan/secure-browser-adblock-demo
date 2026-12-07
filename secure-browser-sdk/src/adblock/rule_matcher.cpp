#include "rules.h"
#include "url.h"

#include <algorithm>

namespace sb::adblock {
namespace {
bool hasMatchingDomain(const RuleSet::Keys& rules, const std::string& host) {
    if (rules.count(host) != 0) {
        return true;
    }
    if (!isIpv4(host)) {
        for (auto dot = host.find('.'); dot != host.npos; dot = host.find('.', dot + 1)) {
            auto suffix = host.substr(dot + 1);
            if (!isIpv4(suffix) && rules.count(suffix) != 0) {
                return true;
            }
        }
    }
    return false;
}
}

sb_decision_t matchRequest(const RuleSet& rules, const sb_request_t& request) {
    const bool isKeyRequired = !rules.m_allowedUrls.empty() || !rules.m_blockedUrlPrefixes.empty();
    const auto url = parseUrl(request.url, isKeyRequired);
    if (!url || rules.m_allowedUrls.count(url->m_key) != 0 ||
        hasMatchingDomain(rules.m_allowedDomains, url->m_host)) {
        return SB_DECISION_ALLOW;
    }
    if (hasMatchingDomain(rules.m_blockedDomains, url->m_host)) {
        return SB_DECISION_BLOCK;
    }
    const bool isPrefixBlocked = std::any_of(rules.m_blockedUrlPrefixes.begin(),
        rules.m_blockedUrlPrefixes.end(), [&url](const std::string& prefix) {
            return url->m_key.compare(0, prefix.size(), prefix) == 0;
        });
    return isPrefixBlocked ? SB_DECISION_BLOCK : SB_DECISION_ALLOW;
}
}
