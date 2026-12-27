#pragma once

#include "adblock/rules.h"

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <string_view>

namespace sb {

enum class RuleAction { ALLOW, BLOCK };
enum class ResourceDecision { ALLOW, BLOCK, NEEDS_VERIFICATION };
enum class VerificationResult { MATCH, NO_MATCH };

struct RuleVerification {
    using IsCancelled = std::function<bool()>;
    // Worker checks must be bounded and observe cancellation before returning.
    std::function<VerificationResult(std::string_view, const IsCancelled&)> check;
    std::chrono::milliseconds timeout;
    VerificationResult fallback;
};

struct ResourceRule {
    adblock::UrlRule pattern;
    RuleAction action;
    int priority; // Higher values take precedence within the owning module.
    std::shared_ptr<const RuleVerification> verification;
};

struct ModuleRules {
    bool isEnabled;
    std::shared_ptr<const std::vector<ResourceRule>> rules;
};
using ConfiguredRules = std::map<std::string, ModuleRules, std::less<>>;

struct ModuleMatches {
    std::vector<const ResourceRule*> rules;
    std::size_t first = 0;
    bool isFirstVerified = false;
};
using RuleMatches = std::map<std::string_view, ModuleMatches>;

class RuleIndex {
public:
    explicit RuleIndex(const ConfiguredRules& modules);
    RuleIndex(const RuleIndex&) = delete;
    RuleIndex& operator=(const RuleIndex&) = delete;
    bool isEmpty() const;
    bool isAdBlockEnabled() const;
    RuleMatches findMatches(std::string_view url, std::uint32_t options) const;

private:
    struct Entry {
        std::string_view module;
        const ResourceRule* rule;
    };

    const ConfiguredRules m_modules;
    std::unordered_map<std::string, std::vector<Entry>> m_domainRules;
    std::vector<Entry> m_urlRules;
};

inline constexpr char ADBLOCK_MODULE[] = "adblock";

// The index owns the rules referenced by matches.
struct PendingRuleEvaluation {
    std::shared_ptr<const RuleIndex> index;
    RuleMatches matches;
    std::string url;
    std::string_view moduleToVerify;

    std::shared_ptr<const RuleVerification> getVerification() const;
};

struct ResourceEvaluation {
    ResourceDecision decision;
    std::unique_ptr<PendingRuleEvaluation> pending;
};

std::vector<ResourceRule> makeAdBlockRules(const adblock::RuleStorage& storage);
ResourceDecision resolveResourceRules(const RuleMatches& matches, std::string_view& moduleToVerify);

} // namespace sb
