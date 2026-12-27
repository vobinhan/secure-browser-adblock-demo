#pragma once

#include "include/cef_resource_request_handler.h"

#include <atomic>
#include <memory>

namespace sb {

class SecurityManagerAdapter;
class ResourceVerification;

class ResourceRequestHandler final : public CefResourceRequestHandler {
public:
    ResourceRequestHandler(std::shared_ptr<SecurityManagerAdapter> security, const CefString& initiator,
                           std::shared_ptr<const std::atomic<bool>> browserClosing);

    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                     CefRefPtr<CefRequest> request, CefRefPtr<CefCallback> callback) override;
    void OnResourceLoadComplete(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                CefRefPtr<CefRequest> request, CefRefPtr<CefResponse> response,
                                URLRequestStatus status, int64_t receivedContentLength) override;

private:
    const std::shared_ptr<SecurityManagerAdapter> m_security;
    const CefString m_initiator;
    const std::shared_ptr<const std::atomic<bool>> m_browserClosing;
    std::shared_ptr<ResourceVerification> m_pending;
    IMPLEMENT_REFCOUNTING(ResourceRequestHandler);
};

}
