#include "resource_request_handler.h"
#include "resource_verification.h"

#include "security_manager/security_manager_adapter.h"
#include "include/cef_parser.h"
#include "include/cef_task.h"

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
                                               const CefString& initiator,
                                               std::shared_ptr<const std::atomic<bool>> browserClosing)
    : m_security(std::move(security)), m_initiator(initiator), m_browserClosing(std::move(browserClosing)) {}

CefResourceRequestHandler::ReturnValue ResourceRequestHandler::OnBeforeResourceLoad(
    CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest> request, CefRefPtr<CefCallback> callback)
{
    if (!request) {
        return RV_CONTINUE;
    }
    ResourceEvaluation evaluation{ResourceDecision::ALLOW, {}};
    try {
        const auto cefUrl = request->GetURL();
        const auto url = cefUrl.ToString();
        const ResourceRequest resource{
            url.c_str(), getResourceType(request->GetResourceType()), getRequestParty(*request, cefUrl, m_initiator)
        };
        evaluation = m_security->checkResourceRequest(resource);
    } catch (...) {
        // Keep default loading when request adaptation fails.
        m_security->recordAllowedRequest();
    }
    if (evaluation.decision == ResourceDecision::NEEDS_VERIFICATION) {
        try {
            CefRefPtr<CefTaskRunner> runner;
            if (callback) {
                runner = CefTaskRunner::GetForThread(TID_IO);
            }
            auto pending = std::make_shared<ResourceVerification>(
                m_security, std::move(evaluation.pending), m_browserClosing, callback, runner);
            evaluation.decision = pending->advance();
            if (evaluation.decision == ResourceDecision::NEEDS_VERIFICATION) {
                m_pending = std::move(pending);
                return RV_CONTINUE_ASYNC;
            }
        } catch (...) {
            // Allocation can fail before ownership of the evaluation is transferred.
            while (evaluation.pending && evaluation.decision == ResourceDecision::NEEDS_VERIFICATION) {
                const auto fallback = evaluation.pending->getVerification()->fallback;
                evaluation.decision = m_security->completeVerification(*evaluation.pending, fallback);
            }
        }
    }
    if (evaluation.decision == ResourceDecision::BLOCK) {
        return RV_CANCEL;
    }
    return RV_CONTINUE;
}

void ResourceRequestHandler::OnResourceLoadComplete(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
    CefRefPtr<CefRequest>, CefRefPtr<CefResponse>, URLRequestStatus, int64_t)
{
    if (m_pending) {
        m_pending->abandon();
        m_pending.reset();
    }
}

}
