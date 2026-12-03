#pragma once

#include "adblock/adblock.h"
#include <memory>

namespace sdk {

// Keep the session alive until CEF has stopped all callbacks that use its features.
class Session final {
public:
    Session();

    bool isValid() const;
    const AdBlock& getAdBlock() const;

private:
    struct HandleDeleter {
        void operator()(sb_sdk* handle) const;
    };

    const std::unique_ptr<sb_sdk, HandleDeleter> m_handle;
    const AdBlock m_adBlock;
};

}
