#pragma once

#include "secure_browser/adblock.h"
#include <cstdint>
#include <optional>

namespace sdk {

class Session;

class AdBlock final {
public:
    struct RuleLoadResult {
        bool isSuccess;
        std::uint64_t lineError;
    };

    AdBlock(const AdBlock&) = delete;
    AdBlock& operator=(const AdBlock&) = delete;

    RuleLoadResult loadRules(const char* path) const;
    bool setEnabled(bool isEnabled) const;
    std::optional<sb_adblock_stats_t> getStats() const;
    bool isRequestBlocked(const char* url, const char* initiator, sb_resource_type_t type) const;

private:
    friend class Session;
    explicit AdBlock(sb_sdk_t* handle);

    sb_sdk_t* const m_handle;
};

}
