#pragma once

#include "adblock/engine.h"

// The definition of the public opaque handle is private to the SDK.
struct sb_sdk {
    explicit sb_sdk(bool isAdBlockEnabled) : m_adBlock(isAdBlockEnabled) {}

    sb::adblock::AdBlockEngine m_adBlock;
};
