#include "rules.h"
#include "url.h"

#include <algorithm>
#include <iterator>

namespace sb::adblock {
namespace {
bool hasMatchingDomain(const RuleSet::Keys& rules, const std::string& host) {
    if (rules.empty()) return false;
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

sb_decision_t matchRequest(const RuleSet& rules, std::string_view targetUrl) {
    const bool isKeyRequired = !rules.m_allowedUrls.empty() || !rules.m_blockedUrlPrefixes.empty();
    const auto url = parseUrl(targetUrl, isKeyRequired);
    if (!url || rules.m_allowedUrls.count(url->m_key) != 0 ||
        hasMatchingDomain(rules.m_allowedDomains, url->m_host)) {
        return SB_DECISION_ALLOW;
    }
    if (hasMatchingDomain(rules.m_blockedDomains, url->m_host)) {
        return SB_DECISION_BLOCK;
    }
    const auto& prefixes = rules.m_blockedUrlPrefixes;
    const auto next = std::upper_bound(prefixes.begin(), prefixes.end(), url->m_key);
    if (next != prefixes.begin()) {
        // With covered prefixes removed, only the closest preceding key can match.
        const auto& prefix = *std::prev(next);
        if (url->m_key.compare(0, prefix.size(), prefix) == 0) return SB_DECISION_BLOCK;
    }
    return SB_DECISION_ALLOW;
}
}
