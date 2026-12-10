#include "resource_request_handler.h"

#include "security_manager/security_manager_adapter.h"
#include "include/cef_parser.h"

#include <utility>

namespace sb {
namespace {

ResourceType getResourceType(cef_resource_type_t type)
{
    switch (type) {
        case RT_SCRIPT: return ResourceType::SCRIPT;
        case RT_IMAGE: return ResourceType::IMAGE;
        case RT_STYLESHEET: return ResourceType::STYLESHEET;
        case RT_XHR: return ResourceType::XHR;
        default: return ResourceType::OTHER;
    }
}

RequestParty getRequestParty(CefRequest& request, const CefString& url, const CefString& initiator)
{
    const auto fetchSite = request.GetHeaderByName("Sec-Fetch-Site");
    if (fetchSite == "cross-site") {
        return RequestParty::THIRD_PARTY;
    }
    if (fetchSite == "same-origin" || fetchSite == "same-site") {
        return RequestParty::FIRST_PARTY;
    }

    // Without fetch metadata, matching origins prove first-party context.
    if (!initiator.empty()) {
        CefURLParts requestParts;
        CefURLParts initiatorParts;
        if (CefParseURL(url, requestParts) && CefParseURL(initiator, initiatorParts)) {
            const CefString requestOrigin(&requestParts.origin);
            if (!requestOrigin.empty() && requestOrigin == CefString(&initiatorParts.origin)) {
                return RequestParty::FIRST_PARTY;
            }
        }
    }
    return RequestParty::UNKNOWN;
}

}

ResourceRequestHandler::ResourceRequestHandler(std::shared_ptr<SecurityManagerAdapter> security,
                                               const CefString& initiator)
    : m_security(std::move(security)), m_initiator(initiator) {}

CefResourceRequestHandler::ReturnValue ResourceRequestHandler::OnBeforeResourceLoad(
    CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest> request, CefRefPtr<CefCallback>)
{
    if (!request) {
        return RV_CONTINUE;
    }
    if (!m_security->hasEnabledResourcePolicies()) {
        m_security->recordAllowedRequest();
        return RV_CONTINUE;
    }

    try {
        const auto cefUrl = request->GetURL();
        const auto url = cefUrl.ToString();
        const ResourceRequest resource{
            url.c_str(), getResourceType(request->GetResourceType()), getRequestParty(*request, cefUrl, m_initiator)
        };
        if (m_security->checkResourceRequest(resource) == ResourceDecision::BLOCK) {
            return RV_CANCEL;
        }
    } catch (...) {
        // Keep default loading when request adaptation fails.
        m_security->recordAllowedRequest();
    }
    return RV_CONTINUE;
}

}
