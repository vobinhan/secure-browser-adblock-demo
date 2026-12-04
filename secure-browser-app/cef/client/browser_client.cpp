#include "browser_client.h"
#include "cef/integration/cef_request_adapter.h"

CefRefPtr<CefResourceRequestHandler> BrowserClient::GetResourceRequestHandler(
    CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, bool, bool,
    const CefString& initiator, bool&) {
    return createRequestHandler(m_adBlock, initiator.ToString());
}

void BrowserClient::OnBeforeClose(CefRefPtr<CefBrowser>) {
    m_onClosed();
}

void BrowserClient::OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                    const CefString& url) {
    if (frame->IsMain()) {
        m_onAddressChange(url.ToString());
        m_onHistoryChange(browser->CanGoBack(), browser->CanGoForward());
    }
}

void BrowserClient::OnLoadingStateChange(CefRefPtr<CefBrowser>, bool, bool canGoBack,
                                         bool canGoForward) {
    m_onHistoryChange(canGoBack, canGoForward);
}

void BrowserClient::OnLoadError(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                               ErrorCode code, const CefString& message, const CefString&) {
    if (frame->IsMain() && code != ERR_ABORTED) {
        m_onLoadError(message.ToString());
    }
}

bool BrowserClient::OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int,
                                  const CefString&, const CefString&, CefLifeSpanHandler::WindowOpenDisposition,
                                  bool, const CefPopupFeatures&, CefWindowInfo&, CefRefPtr<CefClient>&,
                                  CefBrowserSettings&, CefRefPtr<CefDictionaryValue>&, bool*) {
    // This app owns one embedded browser view.
    return true;
}
