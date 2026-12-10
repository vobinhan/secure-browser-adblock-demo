#pragma once

#include <secure_browser_adblock/adblock.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string_view>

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

enum class ResourceDecision {
    ALLOW,
    BLOCK
};

class SecurityManagerAdapter {
public:
    // Callers must finish all policy operations before destroying this instance.
    SecurityManagerAdapter();

    sb_adblock_status_t loadAdBlockRulesFromFile(const char* path);
    sb_adblock_status_t loadAdBlockRulesFromText(std::string_view rules);
    sb_adblock_status_t getAdBlockRuleCounts(sb_adblock_rule_counts_t& counts) const;
    void setAdBlockEnabled(bool isEnabled);

    bool hasEnabledResourcePolicies() const;
    std::uint64_t getBlockedRequestCount() const;
    std::uint64_t getAllowedRequestCount() const;
    void recordAllowedRequest() const;
    ResourceDecision checkResourceRequest(const ResourceRequest& request) const;

private:
    std::unique_ptr<sb_adblock_t, decltype(&sb_adblock_destroy)> m_adBlock{nullptr, sb_adblock_destroy};
    std::atomic<bool> m_isAdBlockEnabled{false};
    mutable std::atomic<std::uint64_t> m_blockedRequestCount{0};
    mutable std::atomic<std::uint64_t> m_allowedRequestCount{0};
};

} // namespace sb
