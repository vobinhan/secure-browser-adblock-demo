#include "cef_adapter.h"
#include "resource_request_handler.h"

#include <utility>

namespace sb {

CefAdapter::CefAdapter(const sb_browser_config_t& config, std::shared_ptr<SecurityManagerAdapter> security)
    : m_security(std::move(security)), m_viewport(config.viewport), m_onFrame(config.on_frame),
      m_userData(config.user_data) {}

CefRefPtr<CefResourceRequestHandler> CefAdapter::GetResourceRequestHandler(
    CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>,
    bool, bool, const CefString& initiator, bool&)
{
    try {
        return new ResourceRequestHandler(m_security, initiator, m_requestsClosing);
    } catch (...) {
        return nullptr;
    }
}

void CefAdapter::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
    m_browser = browser;
}

void CefAdapter::OnBeforeClose(CefRefPtr<CefBrowser>) {
    m_requestsClosing->store(true);
    m_browser = nullptr;
    m_isClosed = true;
}

void CefAdapter::OnAddressChange(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, const CefString& url) {
    if (m_isClosing || m_isClosed || !frame) return;

    try {
        if (!frame->IsMain()) return;
        m_address = url.ToString();
    } catch (...) {
        return;
    }
    emitAddressChange();
}

void CefAdapter::setAddressCallback(sb_on_address_change_fn callback, void* userData) {
    m_onAddressChange = callback;
    m_addressUserData = userData;
    if (!m_address.empty()) {
        emitAddressChange();
    }
}

void CefAdapter::emitAddressChange() const noexcept {
    if (m_onAddressChange) {
        try {
            m_onAddressChange(m_address.c_str(), m_addressUserData);
        } catch (...) {
            // Contain host exceptions while delivering a C callback.
        }
    }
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
    m_popupOrigin = CefPoint(rect.x, rect.y);
}

void CefAdapter::OnPopupShow(CefRefPtr<CefBrowser>, bool show) {
    if (!show) {
        emitFrame({nullptr, 0, 0, 0, m_viewport.device_scale, SB_FRAME_POPUP_HIDDEN, 0, 0});
    }
}

void CefAdapter::OnPaint(CefRefPtr<CefBrowser>, PaintElementType type, const RectList&,
                         const void* buffer, int width, int height) {
    const auto* pixels = static_cast<const uint8_t*>(buffer);
    const auto stride = static_cast<size_t>(width) * 4;
    if (type == PET_POPUP) {
        emitFrame({pixels, width, height, stride, m_viewport.device_scale, SB_FRAME_POPUP,
                   m_popupOrigin.x, m_popupOrigin.y});
    } else {
        emitFrame({pixels, width, height, stride, m_viewport.device_scale, SB_FRAME_VIEW, 0, 0});
    }
}

void CefAdapter::emitFrame(const sb_frame_t& frame) {
    if (m_isClosing || m_isClosed) return;
    m_onFrame(&frame, m_userData);
}

CefRefPtr<CefBrowser> CefAdapter::getActiveBrowser() const {
    if (m_isClosing) {
        return nullptr;
    }
    return m_browser;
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
        m_requestsClosing->store(true);
        browser->GetHost()->CloseBrowser(true);
    }
}

bool CefAdapter::isClosed() const {
    return m_isClosed;
}

}
