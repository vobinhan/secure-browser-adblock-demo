#pragma once

#include "adblock/adblock.h"
#include <memory>

namespace sdk {

class Session final {
public:
    Session();

    bool isValid() const;
    const AdBlock& getAdBlock() const;

private:
    struct HandleDeleter {
        void operator()(sb_sdk_t* handle) const;
    };

    const std::unique_ptr<sb_sdk_t, HandleDeleter> m_handle;
    const AdBlock m_adBlock;
};

}
