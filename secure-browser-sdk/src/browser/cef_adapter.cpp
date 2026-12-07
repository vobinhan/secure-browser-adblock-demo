#include "cef_adapter.h"
#include "include/wrapper/cef_byte_read_handler.h"
#include "include/wrapper/cef_stream_resource_handler.h"

namespace sb {
namespace {

constexpr unsigned char BLOCKED_PAGE[] = R"html(<!doctype html>
<html lang="en">
<meta charset="utf-8">
<title>Page blocked by AdBlock</title>
<link rel="icon" href="data:,">
<body style="background:#f6f7f9">
<h1>Page blocked by AdBlock</h1>
<p>This address matches the active AdBlock rules.</p>
</body>
</html>)html";

sb_resource_type_t mapResourceType(cef_resource_type_t type) {
    switch (type) {
        case RT_MAIN_FRAME: return SB_RESOURCE_DOCUMENT;
        case RT_SUB_FRAME: return SB_RESOURCE_SUBDOCUMENT;
        case RT_SCRIPT: return SB_RESOURCE_SCRIPT;
        case RT_IMAGE: return SB_RESOURCE_IMAGE;
        case RT_STYLESHEET: return SB_RESOURCE_STYLESHEET;
        case RT_XHR: return SB_RESOURCE_XHR;
        default: return SB_RESOURCE_OTHER;
    }
}

class AdBlockRequestHandler final : public CefResourceRequestHandler {
public:
    AdBlockRequestHandler(SecurityManager& security, std::string initiator)
        : m_security(security), m_initiator(std::move(initiator)) {}

    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                     CefRefPtr<CefRequest> request, CefRefPtr<CefCallback>) override {
        m_blockedPage = nullptr;
        bool isBlocked = false;
        try {
            const auto url = request->GetURL().ToString();
            const auto type = request->GetResourceType();
            const sb_request_t input{url.c_str(), m_initiator.empty() ? nullptr : m_initiator.c_str(),
                                     mapResourceType(type)};
            isBlocked = m_security.getAdBlock().checkRequest(input) == SB_DECISION_BLOCK;
            if (!isBlocked) return RV_CONTINUE;
            if (type != RT_MAIN_FRAME) return RV_CANCEL;

            // Commit a local page so a blocked reload replaces the previously visible document.
            const auto stream = CefStreamReader::CreateForHandler(
                new CefByteReadHandler(BLOCKED_PAGE, sizeof(BLOCKED_PAGE) - 1, nullptr));
            if (!stream) return RV_CANCEL;
            m_blockedPage = new CefStreamResourceHandler(403, "Forbidden", "text/html",
                {{"Cache-Control", "no-store"},
                 {"Content-Security-Policy",
                  "sandbox; default-src 'none'; style-src 'unsafe-inline'; img-src data:"}},
                stream);
            return RV_CONTINUE;
        } catch (...) {
            return isBlocked ? RV_CANCEL : RV_CONTINUE;
        }
    }

    CefRefPtr<CefResourceHandler> GetResourceHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                                     CefRefPtr<CefRequest>) override {
        return m_blockedPage;
    }

private:
    SecurityManager& m_security;
    const std::string m_initiator;
    CefRefPtr<CefResourceHandler> m_blockedPage;
    IMPLEMENT_REFCOUNTING(AdBlockRequestHandler);
};

}

CefAdapter::CefAdapter(SecurityManager& security, const sb_browser_config_t& config)
    : m_security(security), m_viewport(config.viewport), m_onFrame(config.on_frame),
      m_userData(config.user_data) {}

void CefAdapter::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
    m_browser = browser;
}

void CefAdapter::OnBeforeClose(CefRefPtr<CefBrowser>) {
    m_browser = nullptr;
    m_isClosed = true;
}

bool CefAdapter::OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString&,
                               const CefString&, CefLifeSpanHandler::WindowOpenDisposition, bool,
                               const CefPopupFeatures&, CefWindowInfo&, CefRefPtr<CefClient>&,
                               CefBrowserSettings&, CefRefPtr<CefDictionaryValue>&, bool*) {
    // The host owns a single browser view.
    return true;
}

void CefAdapter::GetViewRect(CefRefPtr<CefBrowser>, CefRect& rect) {
    rect = CefRect(0, 0, m_viewport.width, m_viewport.height);
}

bool CefAdapter::GetScreenInfo(CefRefPtr<CefBrowser>, CefScreenInfo& info) {
    info.device_scale_factor = m_viewport.device_scale;
    info.rect = CefRect(0, 0, m_viewport.width, m_viewport.height);
    info.available_rect = info.rect;
    return true;
}

void CefAdapter::OnPopupSize(CefRefPtr<CefBrowser>, const CefRect& rect) {
    m_popupRect = rect;
}

void CefAdapter::OnPopupShow(CefRefPtr<CefBrowser>, bool show) {
    if (!show) {
        emitFrame({nullptr, 0, 0, 0, m_viewport.device_scale, SB_FRAME_POPUP_HIDDEN, 0, 0});
    }
}

void CefAdapter::OnPaint(CefRefPtr<CefBrowser>, PaintElementType type, const RectList&,
                         const void* buffer, int width, int height) {
    const bool isPopup = type == PET_POPUP;
    emitFrame({static_cast<const uint8_t*>(buffer), width, height, static_cast<size_t>(width) * 4,
               m_viewport.device_scale, isPopup ? SB_FRAME_POPUP : SB_FRAME_VIEW,
               isPopup ? m_popupRect.x : 0, isPopup ? m_popupRect.y : 0});
}

void CefAdapter::emitFrame(const sb_frame_t& frame) {
    if (m_isClosing || m_isClosed) return;
    m_onFrame(&frame, m_userData);
}

CefRefPtr<CefResourceRequestHandler> CefAdapter::GetResourceRequestHandler(
    CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, bool, bool,
    const CefString& initiator, bool&) {
    try {
        return new AdBlockRequestHandler(m_security, initiator.ToString());
    } catch (...) {
        return nullptr;
    }
}

CefRefPtr<CefBrowser> CefAdapter::getActiveBrowser() const {
    return m_isClosing ? nullptr : m_browser;
}

void CefAdapter::setViewport(const sb_viewport_t& viewport) {
    const bool hasScaleChanged = m_viewport.device_scale != viewport.device_scale;
    m_viewport = viewport;
    const auto host = m_browser->GetHost();
    if (hasScaleChanged) host->NotifyScreenInfoChanged();
    host->WasResized();
}

void CefAdapter::close() {
    if (const auto browser = getActiveBrowser()) {
        m_isClosing = true;
        browser->GetHost()->CloseBrowser(true);
    }
}

bool CefAdapter::isClosed() const {
    return m_isClosed;
}

}
