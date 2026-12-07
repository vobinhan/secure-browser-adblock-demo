#pragma once

#include "cef_adapter.h"
#include <memory>

struct sb_browser {
    explicit sb_browser(CefRefPtr<sb::CefAdapter> adapter) : m_adapter(std::move(adapter)) {}
    const CefRefPtr<sb::CefAdapter> m_adapter;
};

namespace sb {

class BrowserManager {
public:
    sb_status_t create(SecurityManager& security, const sb_browser_config_t& config,
                       sb_browser_t** browser);
    sb_status_t createWindow(SecurityManager& security, const char* initialUrl, const CefSize& size,
                             sb_browser_t** browser);
    sb_status_t createChild(SecurityManager& security, const char* initialUrl,
                            CefWindowHandle parent, const CefSize& size, sb_browser_t** browser);
    sb_status_t resizeChild(CefBrowser& browser, const CefSize& size);
    bool owns(const sb_browser_t* browser) const;
    bool hasBrowser() const;
    void release();

private:
    sb_status_t createBrowser(SecurityManager& security, const sb_browser_config_t& config,
                              const CefWindowInfo& window, sb_browser_t** browser);
    std::unique_ptr<sb_browser> m_browser;
};

}
