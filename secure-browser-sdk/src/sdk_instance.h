#pragma once

#include "security/security_manager.h"

#ifdef SB_WITH_CEF
#include "browser/browser_manager.h"
#include "browser/runtime.h"
#endif

// The definition of the public opaque handle is private to the SDK.
struct sb_sdk {
    explicit sb_sdk(bool isAdBlockEnabled) : m_security(isAdBlockEnabled) {}

    sb::SecurityManager m_security;
#ifdef SB_WITH_CEF
    sb::CefRuntime m_runtime;
    sb::BrowserManager m_browsers;
#endif
};
