#include "browser_manager.h"

#include "include/views/cef_browser_view.h"
#include "include/views/cef_window.h"
#include <X11/Xlib.h>

namespace sb {
namespace {

class BrowserViewDelegate final : public CefBrowserViewDelegate {
public:
    cef_runtime_style_t GetBrowserRuntimeStyle() override { return CEF_RUNTIME_STYLE_ALLOY; }

private:
    IMPLEMENT_REFCOUNTING(BrowserViewDelegate);
};

class BrowserWindowDelegate final : public CefWindowDelegate {
public:
    BrowserWindowDelegate(CefRefPtr<CefBrowserView> view, const CefSize& size)
        : m_view(std::move(view)), m_size(size) {}

    void OnWindowCreated(CefRefPtr<CefWindow> window) override {
        window->SetTitle("Secure Browser - Chromium");
        window->AddChildView(m_view);
        window->CenterWindow(m_size);
        window->Show();
        m_view->RequestFocus();
    }

    void OnWindowDestroyed(CefRefPtr<CefWindow>) override { m_view = nullptr; }

    bool CanClose(CefRefPtr<CefWindow>) override {
        if (!m_view) {
            return true;
        }
        const auto browser = m_view->GetBrowser();
        return !browser || browser->GetHost()->TryCloseBrowser();
    }

    CefSize GetPreferredSize(CefRefPtr<CefView>) override { return m_size; }
    cef_runtime_style_t GetWindowRuntimeStyle() override { return CEF_RUNTIME_STYLE_ALLOY; }

private:
    CefRefPtr<CefBrowserView> m_view;
    const CefSize m_size;
    IMPLEMENT_REFCOUNTING(BrowserWindowDelegate);
};

}

sb_status_t BrowserManager::create(SecurityManager& security, const sb_browser_config_t& config,
                                  sb_browser_t** browser) {
    CefWindowInfo window;
    window.SetAsWindowless(kNullWindowHandle);
    return createBrowser(security, config, window, browser);
}

sb_status_t BrowserManager::createChild(SecurityManager& security, const char* initialUrl,
                                       CefWindowHandle parent, const CefSize& size,
                                       sb_browser_t** browser) {
    CefWindowInfo window;
    window.SetAsChild(parent, CefRect(0, 0, size.width, size.height));
    window.runtime_style = CEF_RUNTIME_STYLE_ALLOY;
    sb_browser_config_t config{};
    config.initial_url = initialUrl;
    return createBrowser(security, config, window, browser);
}

sb_status_t BrowserManager::createBrowser(SecurityManager& security, const sb_browser_config_t& config,
                                         const CefWindowInfo& window, sb_browser_t** browser) {
    if (hasBrowser()) return SB_ERROR_STATE;

    auto next = std::make_unique<sb_browser>(new CefAdapter(security, config));
    CefBrowserSettings settings;
    if (!CefBrowserHost::CreateBrowserSync(window, next->m_adapter, config.initial_url,
                                           settings, nullptr, nullptr)) {
        return SB_ERROR_INTERNAL;
    }

    m_browser = std::move(next);
    *browser = m_browser.get();
    return SB_OK;
}

sb_status_t BrowserManager::resizeChild(CefBrowser& browser, const CefSize& size) {
    const auto host = browser.GetHost();
    const auto window = host->GetWindowHandle();
    auto* display = cef_get_xdisplay();
    if (!display || !window) return SB_ERROR_STATE;
    host->NotifyMoveOrResizeStarted();
    XResizeWindow(display, window, size.width, size.height);
    XFlush(display);
    return SB_OK;
}

sb_status_t BrowserManager::createWindow(SecurityManager& security, const char* initialUrl,
                                        const CefSize& size, sb_browser_t** browser) {
    if (hasBrowser()) return SB_ERROR_STATE;

    auto next = std::make_unique<sb_browser>(new CefAdapter(security, {}));
    const auto view = CefBrowserView::CreateBrowserView(
        next->m_adapter, initialUrl, CefBrowserSettings{}, nullptr, nullptr, new BrowserViewDelegate);
    if (!view || !CefWindow::CreateTopLevelWindow(new BrowserWindowDelegate(view, size))) {
        return SB_ERROR_INTERNAL;
    }

    m_browser = std::move(next);
    *browser = m_browser.get();
    return SB_OK;
}

bool BrowserManager::owns(const sb_browser_t* browser) const {
    return browser && browser == m_browser.get();
}

bool BrowserManager::hasBrowser() const {
    return m_browser != nullptr;
}

void BrowserManager::release() {
    m_browser.reset();
}

}
