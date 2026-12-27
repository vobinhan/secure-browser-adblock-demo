#include "rule_index.h"

#include "adblock/rule_matcher.h"
#include "adblock/url.h"

#include <algorithm>

namespace sb {
namespace {

enum class ModuleDecision { ALLOW, BLOCK, EITHER };

ModuleDecision getModuleDecision(const ModuleMatches& matches)
{
    bool canAllow = false;
    bool canBlock = false;
    for (auto i = matches.first; i < matches.rules.size(); ++i) {
        const auto& rule = *matches.rules[i];
        canAllow |= rule.action == RuleAction::ALLOW;
        canBlock |= rule.action == RuleAction::BLOCK;
        if (canAllow && canBlock) {
            return ModuleDecision::EITHER;
        }
        if (!rule.verification || matches.isFirstVerified) {
            if (canBlock) {
                return ModuleDecision::BLOCK;
            }
            return ModuleDecision::ALLOW;
        }
    }
    if (canBlock) {
        return ModuleDecision::EITHER; // All remaining candidates can fail, giving default Allow.
    }
    return ModuleDecision::ALLOW;
}

} // namespace

RuleIndex::RuleIndex(const ConfiguredRules& modules) : m_modules(modules)
{
    for (const auto& [module, config] : m_modules) {
        if (!config.isEnabled) {
            continue;
        }
        for (const auto& rule : *config.rules) {
            if (rule.pattern.isDomainAnchor) {
                m_domainRules[rule.pattern.pattern].push_back({module, &rule});
            } else {
                m_urlRules.push_back({module, &rule});
            }
        }
    }
}

bool RuleIndex::isEmpty() const
{
    return m_domainRules.empty() && m_urlRules.empty();
}

bool RuleIndex::isAdBlockEnabled() const
{
    return m_modules.at(ADBLOCK_MODULE).isEnabled;
}

RuleMatches RuleIndex::findMatches(std::string_view url, std::uint32_t options) const
{
    RuleMatches matches;
    if (isEmpty()) {
        return matches;
    }
    url = url.substr(0, url.find('#'));
    const auto host = adblock::getHttpHost(url);
    if (!host) {
        return matches;
    }
    auto domain = *host;
    const bool hasParents = adblock::hasParentDomains(domain);
    for (;;) {
        const auto bucket = m_domainRules.find(domain);
        if (bucket != m_domainRules.end()) {
            for (const auto& entry : bucket->second) {
                const auto required = entry.rule->pattern.options;
                if ((required & options) == required) {
                    matches[entry.module].rules.push_back(entry.rule);
                }
            }
        }
        const auto dot = domain.find('.');
        if (!hasParents || dot == std::string::npos) {
            break;
        }
        domain.erase(0, dot + 1);
    }
    for (const auto& entry : m_urlRules) {
        if (adblock::matchesUrlRule(url, *host, options, entry.rule->pattern)) {
            matches[entry.module].rules.push_back(entry.rule);
        }
    }
    for (auto& [module, candidates] : matches) {
        std::stable_sort(candidates.rules.begin(), candidates.rules.end(), [](const auto* left, const auto* right) {
            if (left->priority != right->priority) {
                return left->priority > right->priority;
            }
            return left->action == RuleAction::BLOCK && right->action == RuleAction::ALLOW;
        });
    }
    return matches;
}

std::shared_ptr<const RuleVerification> PendingRuleEvaluation::getVerification() const
{
    const auto& candidates = matches.at(moduleToVerify);
    return candidates.rules[candidates.first]->verification;
}

std::vector<ResourceRule> makeAdBlockRules(const adblock::RuleStorage& storage)
{
    std::vector<ResourceRule> rules;
    rules.reserve(storage.exceptionDomains.size() + storage.urlExceptionRules.size() +
                  storage.blockedDomains.size() + storage.urlBlockRules.size());
    // Preserve AdBlock's exception and match precedence, including URL exceptions over domain blocks.
    for (const auto& domain : storage.exceptionDomains) {
        rules.push_back({{domain, adblock::OPT_NONE, true}, RuleAction::ALLOW, 4, {}});
    }
    for (const auto& rule : storage.urlExceptionRules) {
        rules.push_back({rule, RuleAction::ALLOW, 3, {}});
    }
    for (const auto& domain : storage.blockedDomains) {
        rules.push_back({{domain, adblock::OPT_NONE, true}, RuleAction::BLOCK, 2, {}});
    }
    for (const auto& rule : storage.urlBlockRules) {
        rules.push_back({rule, RuleAction::BLOCK, 1, {}});
    }
    return rules;
}

ResourceDecision resolveResourceRules(const RuleMatches& matches, std::string_view& moduleToVerify)
{
    moduleToVerify = {};
    for (const auto& [module, candidates] : matches) {
        switch (getModuleDecision(candidates)) {
        case ModuleDecision::BLOCK:
            return ResourceDecision::BLOCK;
        case ModuleDecision::EITHER:
            if (moduleToVerify.empty()) {
                moduleToVerify = module;
            }
            break;
        case ModuleDecision::ALLOW:
            break;
        }
    }
    if (!moduleToVerify.empty()) {
        return ResourceDecision::NEEDS_VERIFICATION;
    }
    return ResourceDecision::ALLOW;
}

} // namespace sb
