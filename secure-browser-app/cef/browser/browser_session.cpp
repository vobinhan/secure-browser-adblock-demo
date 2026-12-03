#include "cef/browser/browser_session.h"
#include "cef/client/browser_client.h"

#include <X11/Xlib.h>
#include <utility>

struct BrowserSession::State {
    Display* const m_display;
    const CefRefPtr<BrowserClient> m_client;
    CefRefPtr<CefBrowser> m_browser;
    bool m_isClosing = false;
};

BrowserSession::BrowserSession(const sdk::AdBlock& adBlock, Display* display)
    : m_state(new State{display, new BrowserClient(adBlock), nullptr}) {}

BrowserSession::~BrowserSession() = default;

void BrowserSession::setCallbacks(Callbacks callbacks) {
    m_state->m_client->m_onAddressChange = std::move(callbacks.onAddressChange);
    m_state->m_client->m_onLoadError = std::move(callbacks.onLoadError);
    m_state->m_client->m_onClosed = [this, onClosed = std::move(callbacks.onClosed)] {
        m_state->m_browser = nullptr;
        m_state->m_isClosing = true;
        onClosed();
    };
}

bool BrowserSession::start(std::uintptr_t parentWindow, int width, int height, const std::string& url) {
    CefWindowInfo window;
    window.SetAsChild(static_cast<CefWindowHandle>(parentWindow), CefRect(0, 0, width, height));
    window.runtime_style = CEF_RUNTIME_STYLE_ALLOY;
    CefBrowserSettings settings;
    m_state->m_browser = CefBrowserHost::CreateBrowserSync(window, m_state->m_client, url,
                                                           settings, nullptr, nullptr);
    return m_state->m_browser != nullptr;
}

void BrowserSession::resize(int width, int height) {
    if (!isActive()) return;
    const auto window = m_state->m_browser->GetHost()->GetWindowHandle();
    if (window) {
        XResizeWindow(m_state->m_display, window, width, height);
        XFlush(m_state->m_display);
    }
}

void BrowserSession::navigate(const std::string& url) {
    if (isActive()) m_state->m_browser->GetMainFrame()->LoadURL(url);
}

bool BrowserSession::canGoBack() const {
    return isActive() && m_state->m_browser->CanGoBack();
}

bool BrowserSession::canGoForward() const {
    return isActive() && m_state->m_browser->CanGoForward();
}

void BrowserSession::goBack() {
    if (canGoBack()) m_state->m_browser->GoBack();
}

void BrowserSession::goForward() {
    if (canGoForward()) m_state->m_browser->GoForward();
}

void BrowserSession::reload() {
    if (isActive()) m_state->m_browser->ReloadIgnoreCache();
}

bool BrowserSession::isClosing() const {
    return m_state->m_isClosing;
}

bool BrowserSession::requestClose() {
    if (!m_state->m_browser) return false;
    if (!isClosing()) {
        m_state->m_isClosing = true;
        m_state->m_browser->GetHost()->CloseBrowser(true);
    }
    return true;
}

bool BrowserSession::isActive() const {
    return m_state->m_browser && !isClosing();
}
