#pragma once

#include "cef_adapter/cef_adapter.h"
#include <memory>

struct sb_browser {
    explicit sb_browser(CefRefPtr<sb::CefAdapter> adapter) : m_adapter(std::move(adapter)) {}
    const CefRefPtr<sb::CefAdapter> m_adapter;
};

namespace sb {

class BrowserManager {
public:
    explicit BrowserManager(std::shared_ptr<SecurityManagerAdapter> security);

    sb_status_t create(const sb_browser_config_t& config, sb_browser_t** browser);
    sb_status_t createWindow(const char* initialUrl, const CefSize& size, sb_browser_t** browser);
    sb_status_t createChild(const char* initialUrl, CefWindowHandle parent,
                            const CefSize& size, sb_browser_t** browser);
    sb_status_t resizeChild(CefBrowser& browser, const CefSize& size);
    bool owns(const sb_browser_t* browser) const;
    bool hasBrowser() const;
    void release();

private:
    sb_status_t createBrowser(const sb_browser_config_t& config,
                              const CefWindowInfo& window, sb_browser_t** browser);
    const std::shared_ptr<SecurityManagerAdapter> m_security;
    std::unique_ptr<sb_browser> m_browser;
};

}
