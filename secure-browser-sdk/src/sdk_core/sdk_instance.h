#pragma once

#ifdef SB_WITH_CEF
#include "browser_manager/browser_manager.h"
#include "cef_runtime/runtime.h"
#include "security_manager/security_manager_adapter.h"
#include <memory>
#endif

// The definition of the public opaque handle is private to the SDK.
struct sb_sdk {
#ifdef SB_WITH_CEF
    const std::shared_ptr<sb::SecurityManagerAdapter> m_security = std::make_shared<sb::SecurityManagerAdapter>();
    sb::CefRuntime m_runtime;
    sb::BrowserManager m_browsers{m_security};
#endif
};
