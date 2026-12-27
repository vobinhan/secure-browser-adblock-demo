#pragma once

#include "include/cef_callback.h"
#include "include/cef_task.h"
#include "security_manager/security_manager_adapter.h"

namespace sb {

// Owned by the CEF resource handler and accessed by CEF I/O tasks.
class ResourceVerification : public std::enable_shared_from_this<ResourceVerification> {
public:
    ResourceVerification(std::shared_ptr<SecurityManagerAdapter> security,
                         std::unique_ptr<PendingRuleEvaluation> pending,
                         std::shared_ptr<const std::atomic<bool>> browserClosing,
                         CefRefPtr<CefCallback> callback, CefRefPtr<CefTaskRunner> runner);
    ~ResourceVerification();

    ResourceDecision advance();
    void abandon();

private:
    bool schedule(const std::shared_ptr<const RuleVerification>& verification);
    void complete(const VerificationWorker::Cancellation& attempt, VerificationResult result);
    bool isBrowserClosing() const;

    const std::shared_ptr<SecurityManagerAdapter> m_security;
    std::unique_ptr<PendingRuleEvaluation> m_pending;
    const std::shared_ptr<const std::atomic<bool>> m_browserClosing;
    CefRefPtr<CefCallback> m_callback;
    const CefRefPtr<CefTaskRunner> m_runner;
    VerificationWorker::Cancellation m_attempt;
};

} // namespace sb
