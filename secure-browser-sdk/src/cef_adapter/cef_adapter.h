#pragma once

#include "secure_browser/browser.h"
#include "include/cef_client.h"

#include <atomic>
#include <memory>
#include <string>

namespace sb {

class SecurityManagerAdapter;

class CefAdapter final : public CefClient,
                         public CefLifeSpanHandler,
                         public CefDisplayHandler,
                         public CefRequestHandler,
                         public CefRenderHandler {
public:
    CefAdapter(const sb_browser_config_t& config, std::shared_ptr<SecurityManagerAdapter> security);

    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
    CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(
        CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefRequest> request,
        bool isNavigation, bool isDownload, const CefString& initiator, bool& disableDefaultHandling) override;
    // Only OSR clients supply a frame callback.
    CefRefPtr<CefRenderHandler> GetRenderHandler() override {
        if (m_onFrame) {
            return this;
        }
        return nullptr;
    }

    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;
    void OnAddressChange(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, const CefString& url) override;
    bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString&,
                       const CefString&, CefLifeSpanHandler::WindowOpenDisposition, bool,
                       const CefPopupFeatures&, CefWindowInfo&, CefRefPtr<CefClient>&,
                       CefBrowserSettings&, CefRefPtr<CefDictionaryValue>&, bool*) override;

    void GetViewRect(CefRefPtr<CefBrowser>, CefRect& rect) override;
    bool GetScreenInfo(CefRefPtr<CefBrowser>, CefScreenInfo& info) override;
    void OnPopupSize(CefRefPtr<CefBrowser>, const CefRect& rect) override;
    void OnPopupShow(CefRefPtr<CefBrowser>, bool show) override;
    void OnPaint(CefRefPtr<CefBrowser>, PaintElementType, const RectList&,
                 const void* buffer, int width, int height) override;

    CefRefPtr<CefBrowser> getActiveBrowser() const;
    void setAddressCallback(sb_on_address_change_fn callback, void* userData);
    void setViewport(const sb_viewport_t& viewport);
    void close();
    bool isClosed() const;

private:
    void emitFrame(const sb_frame_t& frame);
    void emitAddressChange() const noexcept;

    const std::shared_ptr<SecurityManagerAdapter> m_security;
    const std::shared_ptr<std::atomic<bool>> m_requestsClosing = std::make_shared<std::atomic<bool>>(false);
    sb_viewport_t m_viewport;
    const sb_on_frame_fn m_onFrame;
    void* const m_userData;
    CefRefPtr<CefBrowser> m_browser;
    std::string m_address;
    sb_on_address_change_fn m_onAddressChange = nullptr;
    void* m_addressUserData = nullptr;
    CefPoint m_popupOrigin;
    bool m_isClosing = false;
    bool m_isClosed = false;
    IMPLEMENT_REFCOUNTING(CefAdapter);
};

}
