#include "rule_matcher.h"

#include <algorithm>

namespace sb::adblock {
namespace {

bool hasParentDomains(std::string_view domain)
{
    return domain.find_first_not_of("0123456789.") != std::string_view::npos;
}

bool matchesDomain(std::string_view host, std::string_view domain)
{
    if (host == domain) {
        return true;
    }
    if (host.size() <= domain.size() || !hasParentDomains(host)) {
        return false;
    }
    const auto start = host.size() - domain.size();
    return host[start - 1] == '.' && host.substr(start) == domain;
}

} // namespace

AdBlockMatcher::AdBlockMatcher(const RuleStorage& storage) : m_storage(storage)
{
}

bool AdBlockMatcher::isDomainInSet(std::string_view domain,
                                  const std::unordered_set<std::string>& domains)
{
    if (domains.empty()) {
        return false;
    }
    std::string candidate(domain);
    if (!hasParentDomains(domain)) {
        return domains.find(candidate) != domains.end();
    }
    for (;;) {
        if (domains.find(candidate) != domains.end()) {
            return true;
        }
        const auto dot = candidate.find('.');
        if (dot == std::string::npos) {
            return false;
        }
        candidate.erase(0, dot + 1);
    }
}

bool AdBlockMatcher::matchesUrlRules(const WebRequest& request, const std::vector<UrlRule>& rules)
{
    return std::any_of(rules.begin(), rules.end(), [&](const UrlRule& rule) {
        if ((rule.options & request.options) != rule.options) {
            return false;
        }
        if (rule.isDomainAnchor) {
            return matchesDomain(request.domain, rule.pattern);
        }
        return request.url.find(rule.pattern) != std::string_view::npos;
    });
}

bool AdBlockMatcher::shouldBlock(const WebRequest& request) const
{
    if (isDomainInSet(request.domain, m_storage.exceptionDomains)) {
        return false;
    }
    if (matchesUrlRules(request, m_storage.urlExceptionRules)) {
        return false;
    }
    if (isDomainInSet(request.domain, m_storage.blockedDomains)) {
        return true;
    }
    return matchesUrlRules(request, m_storage.urlBlockRules);
}

} // namespace sb::adblock
