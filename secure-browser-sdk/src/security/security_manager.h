#pragma once

#include "../adblock/engine.h"

namespace sb {

class SecurityManager {
public:
    explicit SecurityManager(bool isAdBlockEnabled) : m_adBlock(isAdBlockEnabled) {}

    adblock::AdBlockEngine& getAdBlock() noexcept { return m_adBlock; }

private:
    adblock::AdBlockEngine m_adBlock;
};

}
