#include "rule_matcher.h"
#include "url.h"

#include <algorithm>

namespace sb::adblock {

bool hasParentDomains(std::string_view domain)
{
    return domain.find_first_not_of("0123456789.") != std::string_view::npos;
}

namespace {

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

bool isDomainInSet(std::string_view domain, const std::unordered_set<std::string>& domains)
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

bool matchesUrlRules(std::string_view url, std::string_view domain, std::uint32_t options,
                     const std::vector<UrlRule>& rules)
{
    return std::any_of(rules.begin(), rules.end(), [&](const UrlRule& rule) {
        return matchesUrlRule(url, domain, options, rule);
    });
}

} // namespace

bool matchesUrlRule(std::string_view url, std::string_view domain, std::uint32_t options, const UrlRule& rule)
{
    if ((rule.options & options) != rule.options) {
        return false;
    }
    if (rule.isDomainAnchor) {
        return matchesDomain(domain, rule.pattern);
    }
    return url.find(rule.pattern) != std::string_view::npos;
}

AdBlockMatcher::AdBlockMatcher(const RuleStorage& storage) : m_storage(storage)
{
}

bool AdBlockMatcher::shouldBlock(std::string_view url, std::uint32_t options) const
{
    const auto requestUrl = url.substr(0, url.find('#'));
    const auto domain = getHttpHost(requestUrl);
    if (!domain) {
        return false;
    }
    if (isDomainInSet(*domain, m_storage.exceptionDomains) ||
        matchesUrlRules(requestUrl, *domain, options, m_storage.urlExceptionRules)) {
        return false;
    }
    if (isDomainInSet(*domain, m_storage.blockedDomains)) {
        return true;
    }
    return matchesUrlRules(requestUrl, *domain, options, m_storage.urlBlockRules);
}

} // namespace sb::adblock
