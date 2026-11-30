#pragma once

#include "include/cef_client.h"
#include "secure_browser/adblock.h"
#include <functional>
#include <string>

class BrowserClient final : public CefClient,
                            public CefLifeSpanHandler,
                            public CefDisplayHandler,
                            public CefLoadHandler,
                            public CefRequestHandler {
public:
    explicit BrowserClient(sb_sdk_t* sdk) : m_sdk(sdk) {}

    // These callbacks are invoked on the CEF UI thread, which is the Qt thread.
    std::function<void(const std::string&)> m_onAddressChange;
    std::function<void(const std::string&)> m_onTitleChange;
    std::function<void(const std::string&)> m_onLoadError;
    std::function<void()> m_onClosed;

    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
    void OnBeforeClose(CefRefPtr<CefBrowser>) override;
    void OnAddressChange(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, const CefString&) override;
    void OnTitleChange(CefRefPtr<CefBrowser>, const CefString&) override;
    void OnLoadError(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, ErrorCode,
                     const CefString&, const CefString&) override;
    bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString&,
                       const CefString&, CefLifeSpanHandler::WindowOpenDisposition, bool, const CefPopupFeatures&,
                       CefWindowInfo&, CefRefPtr<CefClient>&, CefBrowserSettings&,
                       CefRefPtr<CefDictionaryValue>&, bool*) override;
    CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(
        CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, bool, bool,
        const CefString&, bool&) override;

private:
    sb_sdk_t* const m_sdk;
    IMPLEMENT_REFCOUNTING(BrowserClient);
};
