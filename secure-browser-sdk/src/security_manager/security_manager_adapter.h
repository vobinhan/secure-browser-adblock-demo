#pragma once

#include "adblock/rule_loader.h"
#include "rule_index.h"
#include "verification_worker.h"

#include <atomic>
#include <cstdint>

namespace sb {

enum class ResourceType {
    OTHER,
    SCRIPT,
    IMAGE,
    STYLESHEET,
    XHR
};

enum class RequestParty {
    UNKNOWN,
    FIRST_PARTY,
    THIRD_PARTY
};

struct ResourceRequest {
    const char* url; // Borrowed NUL-terminated URL, valid for the call.
    ResourceType type = ResourceType::OTHER;
    RequestParty party = RequestParty::UNKNOWN;
};

class SecurityManagerAdapter {
public:
    explicit SecurityManagerAdapter(std::size_t verificationQueueCapacity = 16);
    adblock::LoadResult loadAdBlockRules(const std::filesystem::path& path);
    adblock::LoadResult loadAdBlockRules(std::istream& rules);
    void setAdBlockEnabled(bool isEnabled);

    // Internal registration for additional resource modules.
    void publishModuleRules(std::string module, std::vector<ResourceRule> rules, bool isEnabled);
    bool isAdBlockEnabled() const;
    std::uint64_t getBlockedRequestCount() const;
    std::uint64_t getAllowedRequestCount() const;
    void recordAllowedRequest() const;
    ResourceEvaluation checkResourceRequest(const ResourceRequest& request) const;
    ResourceDecision completeVerification(PendingRuleEvaluation& pending, VerificationResult result) const;
    bool queueVerification(VerificationWorker::Cancellation cancellation, std::function<void()> runCheck);
    bool isVerificationStopped() const;
    void stopVerification();

private:
    void updateAdBlockRules(const adblock::RuleStorage& storage);
    void publishRules(ConfiguredRules next);

    std::mutex m_updateMutex;
    ConfiguredRules m_modules;
    std::shared_ptr<const RuleIndex> m_index;
    mutable std::atomic<std::uint64_t> m_blockedRequestCount{0};
    mutable std::atomic<std::uint64_t> m_allowedRequestCount{0};
    VerificationWorker m_worker;
};

} // namespace sb
