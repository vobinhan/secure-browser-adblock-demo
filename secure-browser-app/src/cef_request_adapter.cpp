#include "cef_bridge.h"
#include "include/wrapper/cef_byte_read_handler.h"
#include "include/wrapper/cef_stream_resource_handler.h"
#include <QDebug>
#include <QString>
#include <QUrl>
#include <utility>

namespace {
constexpr unsigned char BLOCKED_PAGE[] = R"html(<!doctype html>
<html lang="en">
<meta charset="utf-8">
<title>Page blocked by AdBlock</title>
<link rel="icon" href="data:,">
<h1>Page blocked by AdBlock</h1>
<p>Turn off AdBlock to load this page.</p>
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

class RequestBridge final : public CefResourceRequestHandler {
public:
    RequestBridge(sb_sdk_t* sdk, std::string initiator)
        : m_sdk(sdk), m_initiator(std::move(initiator)) {}

    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame>,
                                     CefRefPtr<CefRequest> request, CefRefPtr<CefCallback>) override {
        const auto url = request->GetURL().ToString();
        const auto type = request->GetResourceType();
        const sb_request_t context{url.c_str(), m_initiator.empty() ? nullptr : m_initiator.c_str(),
                                   mapResourceType(type)};
        sb_decision_t decision = SB_DECISION_ALLOW;
        const bool isBlocked = sb_adblock_check_request(m_sdk, &context, &decision) == SB_OK &&
                               decision == SB_DECISION_BLOCK;
        if (browser) {
            const auto host = QUrl(QString::fromStdString(url)).host();
            if (!host.isEmpty()) {
                qInfo().noquote() << host << (isBlocked ? "BLOCKED" : "ALLOWED");
            }
        }

        m_isDocumentBlocked = false;
        if (isBlocked) {
            if (type != RT_MAIN_FRAME) return RV_CANCEL;
            // Canceling a top-level load leaves the previous page visible.
            m_isDocumentBlocked = true;
        }
        return RV_CONTINUE;
    }

    CefRefPtr<CefResourceHandler> GetResourceHandler(CefRefPtr<CefBrowser>, 
                                                     CefRefPtr<CefFrame>,
                                                     CefRefPtr<CefRequest>) override 
    {
        if (!m_isDocumentBlocked) return nullptr;
        const auto stream = CefStreamReader::CreateForHandler(
            new CefByteReadHandler(BLOCKED_PAGE, sizeof(BLOCKED_PAGE) - 1, nullptr));
        return new CefStreamResourceHandler(403, "Forbidden", "text/html",
            {{"Cache-Control", "no-store"},
             {"Content-Security-Policy", "sandbox; default-src 'none'; img-src data:"}},
            stream);
    }

private:
    sb_sdk_t* const m_sdk;
    const std::string m_initiator;
    bool m_isDocumentBlocked = false;
    IMPLEMENT_REFCOUNTING(RequestBridge);
};
}

CefRefPtr<CefResourceRequestHandler> BrowserClient::GetResourceRequestHandler(
    CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, bool, bool,
    const CefString& initiator, bool&) {
    return new RequestBridge(m_sdk, initiator.ToString());
}
