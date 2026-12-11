#pragma once

#include "adblock/rule_loader.h"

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

enum class ResourceDecision {
    ALLOW,
    BLOCK
};

class SecurityManagerAdapter {
public:
    adblock::LoadResult loadAdBlockRules(const std::filesystem::path& path);
    adblock::LoadResult loadAdBlockRules(std::istream& rules);
    void setAdBlockEnabled(bool isEnabled);

    bool hasEnabledResourcePolicies() const;
    std::uint64_t getBlockedRequestCount() const;
    std::uint64_t getAllowedRequestCount() const;
    void recordAllowedRequest() const;
    ResourceDecision checkResourceRequest(const ResourceRequest& request) const;

private:
    adblock::AdBlockLoader m_adBlockRules;
    std::atomic<bool> m_isAdBlockEnabled{false};
    mutable std::atomic<std::uint64_t> m_blockedRequestCount{0};
    mutable std::atomic<std::uint64_t> m_allowedRequestCount{0};
};

} // namespace sb
