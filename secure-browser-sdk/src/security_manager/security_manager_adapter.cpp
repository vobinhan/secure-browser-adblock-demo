#include "security_manager_adapter.h"
#include "adblock/url.h"

#include <cstdint>
#include <stdexcept>
#include <utility>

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

SecurityManagerAdapter::SecurityManagerAdapter(std::size_t verificationQueueCapacity)
    : m_modules{{ADBLOCK_MODULE, {false, std::make_shared<const std::vector<ResourceRule>>()}}},
      m_index(std::make_shared<const RuleIndex>(m_modules)), m_worker(verificationQueueCapacity)
{
}

adblock::LoadResult SecurityManagerAdapter::loadAdBlockRules(const std::filesystem::path& path)
{
    std::lock_guard lock(m_updateMutex);
    adblock::AdBlockLoader loader;
    const auto result = loader.loadFromFile(path);
    if (result == adblock::LoadResult::OK) {
        updateAdBlockRules(*loader.getStorage());
    }
    return result;
}

adblock::LoadResult SecurityManagerAdapter::loadAdBlockRules(std::istream& rules)
{
    std::lock_guard lock(m_updateMutex);
    adblock::AdBlockLoader loader;
    const auto result = loader.loadFromStream(rules);
    if (result == adblock::LoadResult::OK) {
        updateAdBlockRules(*loader.getStorage());
    }
    return result;
}

void SecurityManagerAdapter::updateAdBlockRules(const adblock::RuleStorage& storage)
{
    auto next = m_modules;
    next.at(ADBLOCK_MODULE).rules = std::make_shared<const std::vector<ResourceRule>>(makeAdBlockRules(storage));
    publishRules(std::move(next));
}

void SecurityManagerAdapter::publishRules(ConfiguredRules next)
{
    auto index = std::make_shared<const RuleIndex>(next);
    m_modules.swap(next);
    std::atomic_store(&m_index, std::move(index));
}

void SecurityManagerAdapter::setAdBlockEnabled(bool isEnabled)
{
    std::lock_guard lock(m_updateMutex);
    if (m_modules.at(ADBLOCK_MODULE).isEnabled == isEnabled) {
        return;
    }
    auto next = m_modules;
    next.at(ADBLOCK_MODULE).isEnabled = isEnabled;
    publishRules(std::move(next));
}

void SecurityManagerAdapter::publishModuleRules(std::string module, std::vector<ResourceRule> rules, bool isEnabled)
{
    if (module.empty() || module == ADBLOCK_MODULE) {
        throw std::invalid_argument("invalid resource module ID");
    }
    for (auto& rule : rules) {
        if (rule.pattern.isDomainAnchor) {
            const auto domain = adblock::normalizeDomain(rule.pattern.pattern);
            if (!domain) {
                throw std::invalid_argument("invalid resource rule domain");
            }
            rule.pattern.pattern = *domain;
        }
        if (rule.pattern.pattern.empty()) {
            throw std::invalid_argument("empty resource rule pattern");
        }
        if (rule.verification) {
            if (!rule.verification->check || rule.verification->timeout.count() <= 0) {
                throw std::invalid_argument("invalid resource rule verification");
            }
            rule.verification = std::make_shared<const RuleVerification>(*rule.verification);
        }
    }
    std::lock_guard lock(m_updateMutex);
    auto next = m_modules;
    next.insert_or_assign(std::move(module), ModuleRules{
        isEnabled, std::make_shared<const std::vector<ResourceRule>>(std::move(rules))
    });
    publishRules(std::move(next));
}

bool SecurityManagerAdapter::isAdBlockEnabled() const
{
    return std::atomic_load(&m_index)->isAdBlockEnabled();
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

ResourceEvaluation SecurityManagerAdapter::checkResourceRequest(const ResourceRequest& request) const
{
    const auto index = std::atomic_load(&m_index);
    if (!request.url || index->isEmpty()) {
        recordAllowedRequest();
        return {ResourceDecision::ALLOW, {}};
    }

    const auto options = toAdBlockResourceOption(request.type) | toAdBlockPartyOption(request.party);
    auto matches = index->findMatches(request.url, options);
    const auto adBlock = matches.find(ADBLOCK_MODULE);
    if (adBlock != matches.end() && adBlock->second.rules.front()->action == RuleAction::BLOCK) {
        m_blockedRequestCount.fetch_add(1, std::memory_order_relaxed);
        return {ResourceDecision::BLOCK, {}};
    }

    std::string_view moduleToVerify;
    const auto decision = resolveResourceRules(matches, moduleToVerify);
    std::unique_ptr<PendingRuleEvaluation> pending;
    if (decision == ResourceDecision::NEEDS_VERIFICATION) {
        pending = std::make_unique<PendingRuleEvaluation>(PendingRuleEvaluation{
            index, std::move(matches), request.url, moduleToVerify
        });
    }
    recordAllowedRequest(); // This counter represents AdBlock's own decision.
    return {decision, std::move(pending)};
}

ResourceDecision SecurityManagerAdapter::completeVerification(PendingRuleEvaluation& pending,
                                                               VerificationResult result) const
{
    auto& candidates = pending.matches.at(pending.moduleToVerify);
    if (result == VerificationResult::MATCH) {
        candidates.isFirstVerified = true;
    } else {
        ++candidates.first;
    }
    return resolveResourceRules(pending.matches, pending.moduleToVerify);
}

bool SecurityManagerAdapter::queueVerification(VerificationWorker::Cancellation cancellation,
                                               std::function<void()> runCheck)
{
    return m_worker.trySubmit(std::move(cancellation), std::move(runCheck));
}

bool SecurityManagerAdapter::isVerificationStopped() const
{
    return m_worker.isStopped();
}

void SecurityManagerAdapter::stopVerification()
{
    m_worker.stop();
}

} // namespace sb
