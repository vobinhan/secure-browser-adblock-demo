#pragma once

#include "include/cef_resource_request_handler.h"

#include <memory>

namespace sb {

class SecurityManagerAdapter;

class ResourceRequestHandler final : public CefResourceRequestHandler {
public:
    ResourceRequestHandler(std::shared_ptr<SecurityManagerAdapter> security, const CefString& initiator);

    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                     CefRefPtr<CefRequest> request, CefRefPtr<CefCallback> callback) override;

private:
    const std::shared_ptr<SecurityManagerAdapter> m_security;
    const CefString m_initiator;
    IMPLEMENT_REFCOUNTING(ResourceRequestHandler);
};

}
