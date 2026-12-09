#pragma once

#include "secure_browser/browser.h"
#include "../security/security_manager.h"
#include "include/cef_client.h"

namespace sb {

class CefAdapter final : public CefClient,
                         public CefLifeSpanHandler,
                         public CefRenderHandler,
                         public CefRequestHandler {
public:
    CefAdapter(SecurityManager& security, const sb_browser_config_t& config);

    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    // Only OSR clients supply a frame callback.
    CefRefPtr<CefRenderHandler> GetRenderHandler() override {
        if (m_onFrame) {
            return this;
        }
        return nullptr;
    }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }

    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;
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
    CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(
        CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, bool, bool,
        const CefString&, bool&) override;

    CefRefPtr<CefBrowser> getActiveBrowser() const;
    void setViewport(const sb_viewport_t& viewport);
    void close();
    bool isClosed() const;

private:
    void emitFrame(const sb_frame_t& frame);

    SecurityManager& m_security;
    sb_viewport_t m_viewport;
    const sb_on_frame_fn m_onFrame;
    void* const m_userData;
    CefRefPtr<CefBrowser> m_browser;
    CefPoint m_popupOrigin;
    bool m_isClosing = false;
    bool m_isClosed = false;
    IMPLEMENT_REFCOUNTING(CefAdapter);
};

}
gì