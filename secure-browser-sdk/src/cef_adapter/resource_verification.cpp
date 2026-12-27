#include "resource_verification.h"

#include <utility>

namespace sb {
namespace {

class VerificationTask final : public CefTask {
public:
    explicit VerificationTask(std::function<void()> callback) : m_callback(std::move(callback)) {}
    void Execute() override { m_callback(); }

private:
    const std::function<void()> m_callback;
    IMPLEMENT_REFCOUNTING(VerificationTask);
};

} // namespace

ResourceVerification::ResourceVerification(std::shared_ptr<SecurityManagerAdapter> security,
                                           std::unique_ptr<PendingRuleEvaluation> pending,
                                           std::shared_ptr<const std::atomic<bool>> browserClosing,
                                           CefRefPtr<CefCallback> callback, CefRefPtr<CefTaskRunner> runner)
    : m_security(std::move(security)), m_pending(std::move(pending)), m_browserClosing(std::move(browserClosing)),
      m_callback(std::move(callback)), m_runner(std::move(runner))
{
}

ResourceVerification::~ResourceVerification()
{
    abandon();
}

bool ResourceVerification::isBrowserClosing() const
{
    return m_browserClosing && m_browserClosing->load();
}

void ResourceVerification::abandon()
{
    if (m_attempt) {
        m_attempt->store(true);
        m_attempt.reset();
    }
    m_callback = nullptr;
    m_pending.reset();
}

ResourceDecision ResourceVerification::advance()
{
    auto decision = ResourceDecision::NEEDS_VERIFICATION;
    while (decision == ResourceDecision::NEEDS_VERIFICATION) {
        const auto verification = m_pending->getVerification();
        if (schedule(verification)) {
            return decision;
        }
        decision = m_security->completeVerification(*m_pending, verification->fallback);
    }
    m_pending.reset();
    return decision;
}

bool ResourceVerification::schedule(const std::shared_ptr<const RuleVerification>& verification)
{
    if (!m_callback || !m_runner || isBrowserClosing()) {
        return false;
    }
    try {
        const auto weakRequest = weak_from_this();
        const auto attempt = std::make_shared<std::atomic<bool>>(false);
        const auto deadline = std::chrono::steady_clock::now() + verification->timeout;
        const auto fallback = verification->fallback;
        if (!m_security->queueVerification(attempt, [weakRequest, attempt, verification, deadline,
                                                   closing = m_browserClosing, runner = m_runner,
                                                   url = m_pending->url] {
                const auto isCancelled = [attempt, closing, deadline] {
                    return attempt->load() || (closing && closing->load()) ||
                           std::chrono::steady_clock::now() >= deadline;
                };
                if (isCancelled()) {
                    return;
                }
                auto result = verification->fallback;
                try {
                    result = verification->check(url, isCancelled);
                } catch (...) {
                    // A failed check uses the policy's declared fallback.
                }
                if (!isCancelled()) {
                    runner->PostTask(new VerificationTask([weakRequest, attempt, deadline, verification, result] {
                        if (const auto request = weakRequest.lock()) {
                            if (std::chrono::steady_clock::now() >= deadline) {
                                request->complete(attempt, verification->fallback);
                            } else {
                                request->complete(attempt, result);
                            }
                        }
                    }));
                }
            })) {
            return false;
        }
        m_attempt = attempt;
        if (m_runner->PostDelayedTask(new VerificationTask([weakRequest, attempt, fallback] {
                if (const auto request = weakRequest.lock()) {
                    request->complete(attempt, fallback);
                }
            }), verification->timeout.count())) {
            return true;
        }
    } catch (...) {
        // A scheduling failure is equivalent to unavailable verification.
    }
    if (m_attempt) {
        m_attempt->store(true);
        m_attempt.reset();
    }
    return false;
}

void ResourceVerification::complete(const VerificationWorker::Cancellation& attempt, VerificationResult result)
{
    if (m_attempt != attempt || !m_callback) {
        return;
    }
    if (isBrowserClosing() || m_security->isVerificationStopped()) {
        abandon();
        return;
    }
    m_attempt->store(true);
    m_attempt.reset();
    auto decision = m_security->completeVerification(*m_pending, result);
    if (decision == ResourceDecision::NEEDS_VERIFICATION) {
        decision = advance();
    }
    if (decision == ResourceDecision::NEEDS_VERIFICATION) {
        return;
    }
    const auto callback = std::move(m_callback);
    m_pending.reset();
    if (decision == ResourceDecision::BLOCK) {
        callback->Cancel();
    } else {
        callback->Continue();
    }
}

} // namespace sb
