#pragma once

#include "include/cef_client.h"
#include <functional>
#include <string>

namespace sdk {
class AdBlock;
}

class BrowserClient final : public CefClient,
                            public CefLifeSpanHandler,
                            public CefDisplayHandler,
                            public CefLoadHandler,
                            public CefRequestHandler {
public:
    explicit BrowserClient(const sdk::AdBlock& adBlock) : m_adBlock(adBlock) {}

    // These callbacks run on the CEF UI thread shared with Qt.
    std::function<void(const std::string&)> m_onAddressChange;
    std::function<void(const std::string&)> m_onLoadError;
    std::function<void(bool, bool)> m_onHistoryChange;
    std::function<void()> m_onClosed;

    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
    CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(
        CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, bool, bool,
        const CefString& initiator, bool&) override;
    void OnBeforeClose(CefRefPtr<CefBrowser>) override;
    void OnAddressChange(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, const CefString&) override;
    void OnLoadingStateChange(CefRefPtr<CefBrowser>, bool, bool canGoBack, bool canGoForward) override;
    void OnLoadError(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, ErrorCode,
                     const CefString&, const CefString&) override;
    bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString&,
                       const CefString&, CefLifeSpanHandler::WindowOpenDisposition, bool,
                       const CefPopupFeatures&, CefWindowInfo&, CefRefPtr<CefClient>&,
                       CefBrowserSettings&, CefRefPtr<CefDictionaryValue>&, bool*) override;

private:
    const sdk::AdBlock& m_adBlock;
    IMPLEMENT_REFCOUNTING(BrowserClient);
};
