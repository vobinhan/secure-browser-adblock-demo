#include "rules.h"
#include "url.h"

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
    const auto url = parseUrl(request.url, !rules.m_allowedUrls.empty());
    if (!url || rules.m_allowedUrls.count(url->m_key) != 0 ||
        hasMatchingDomain(rules.m_allowedDomains, url->m_host)) {
        return SB_DECISION_ALLOW;
    }
    return hasMatchingDomain(rules.m_blockedDomains, url->m_host) ? SB_DECISION_BLOCK : SB_DECISION_ALLOW;
}
}
