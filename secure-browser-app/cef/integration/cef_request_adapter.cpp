#include "cef_request_adapter.h"
#include "cef/sdk/adblock/adblock.h"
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

sdk::AdBlock::ResourceType mapResourceType(cef_resource_type_t type) {
    using enum sdk::AdBlock::ResourceType;
    switch (type) {
        case RT_MAIN_FRAME: return DOCUMENT;
        case RT_SUB_FRAME: return SUBDOCUMENT;
        case RT_SCRIPT: return SCRIPT;
        case RT_IMAGE: return IMAGE;
        case RT_STYLESHEET: return STYLESHEET;
        case RT_XHR: return XHR;
        default: return OTHER;
    }
}

class RequestBridge final : public CefResourceRequestHandler {
public:
    RequestBridge(const sdk::AdBlock& adBlock, std::string initiator)
        : m_adBlock(adBlock), m_initiator(std::move(initiator)) {}

    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame>,
                                     CefRefPtr<CefRequest> request, CefRefPtr<CefCallback>) override {
        const auto url = request->GetURL().ToString();
        const auto type = request->GetResourceType();
        const auto* initiator = m_initiator.empty() ? nullptr : m_initiator.c_str();
        const bool isBlocked = m_adBlock.isRequestBlocked(url.c_str(), initiator, mapResourceType(type));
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
    const sdk::AdBlock& m_adBlock;
    const std::string m_initiator;
    bool m_isDocumentBlocked = false;
    IMPLEMENT_REFCOUNTING(RequestBridge);
};
}

CefRefPtr<CefResourceRequestHandler> createRequestHandler(
    const sdk::AdBlock& adBlock, std::string initiator) {
    return new RequestBridge(adBlock, std::move(initiator));
}
