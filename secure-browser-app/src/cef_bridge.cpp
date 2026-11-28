#include "cef_bridge.h"
#include "include/wrapper/cef_byte_read_handler.h"
#include "include/wrapper/cef_stream_resource_handler.h"
#include <utility>

namespace {
constexpr unsigned char blocked_page[] = R"html(<!doctype html>
<html lang="en">
<meta charset="utf-8">
<title>Page blocked by AdBlock</title>
<link rel="icon" href="data:,">
<h1>Page blocked by AdBlock</h1>
<p>Turn off AdBlock to load this page.</p>
</html>)html";

sb_resource_type_t translate(cef_resource_type_t type) {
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
        : sdk_(sdk), initiator_(std::move(initiator)) {}

    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                     CefRefPtr<CefRequest> request, CefRefPtr<CefCallback>) override {
        auto url = request->GetURL().ToString();
        const auto type = request->GetResourceType();
        const sb_request_t context{url.c_str(), initiator_.empty() ? nullptr : initiator_.c_str(),
                                   translate(type)};
        blocked_document_ = false;
        sb_decision_t decision = SB_DECISION_ALLOW;
        if (sb_adblock_check_request(sdk_, &context, &decision) == SB_OK &&
            decision == SB_DECISION_BLOCK) {
            if (type != RT_MAIN_FRAME) return RV_CANCEL;
            // Canceling a top-level load leaves the previous page visible.
            blocked_document_ = true;
        }
        return RV_CONTINUE;
    }

    CefRefPtr<CefResourceHandler> GetResourceHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                                     CefRefPtr<CefRequest>) override {
        if (!blocked_document_) return nullptr;
        const auto stream = CefStreamReader::CreateForHandler(
            new CefByteReadHandler(blocked_page, sizeof(blocked_page) - 1, nullptr));
        return new CefStreamResourceHandler(403, "Forbidden", "text/html",
            {{"Cache-Control", "no-store"},
             {"Content-Security-Policy", "sandbox; default-src 'none'; img-src data:"}},
            stream);
    }

private:
    sb_sdk_t* const sdk_;
    const std::string initiator_;
    bool blocked_document_ = false;
    IMPLEMENT_REFCOUNTING(RequestBridge);
};
}

CefRefPtr<CefResourceRequestHandler> BrowserClient::GetResourceRequestHandler(
    CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, bool, bool,
    const CefString& initiator, bool&) {
    return new RequestBridge(sdk_, initiator.ToString());
}

void BrowserClient::OnBeforeClose(CefRefPtr<CefBrowser>) { on_closed(); }

void BrowserClient::OnAddressChange(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                                    const CefString& url) {
    if (frame->IsMain()) {
        on_address(url.ToString());
    }
}

void BrowserClient::OnTitleChange(CefRefPtr<CefBrowser>, const CefString& title) {
    on_title(title.ToString());
}

void BrowserClient::OnLoadError(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                                ErrorCode code, const CefString& message, const CefString&) {
    if (frame->IsMain() && code != ERR_ABORTED) {
        on_load_error(message.ToString());
    }
}

bool BrowserClient::OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int,
                                  const CefString&, const CefString&, CefLifeSpanHandler::WindowOpenDisposition,
                                  bool, const CefPopupFeatures&, CefWindowInfo&,
                                  CefRefPtr<CefClient>&, CefBrowserSettings&,
                                  CefRefPtr<CefDictionaryValue>&, bool*) {
    // The demo owns a single embedded view and tracks only that view's lifecycle.
    return true;
}
