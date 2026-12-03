#pragma once

#include <cstdint>

struct sb_sdk;

namespace sdk {

class Session;

class AdBlock final {
public:
    enum class ResourceType { OTHER, DOCUMENT, SUBDOCUMENT, SCRIPT, IMAGE, STYLESHEET, XHR };

    struct RuleLoadResult {
        bool isSuccess;
        std::uint64_t lineError;
    };

    AdBlock(const AdBlock&) = delete;
    AdBlock& operator=(const AdBlock&) = delete;

    RuleLoadResult loadRules(const char* path) const;
    void setEnabled(bool isEnabled) const;
    std::uint64_t getBlockedCount() const;
    bool isRequestBlocked(const char* url, const char* initiator, ResourceType type) const;

private:
    friend class Session;
    explicit AdBlock(sb_sdk* handle);

    sb_sdk* const m_handle;
};

}
