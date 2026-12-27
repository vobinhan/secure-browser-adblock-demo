#include "verification_worker.h"

#include <algorithm>
#include <utility>

namespace sb {

VerificationWorker::VerificationWorker(std::size_t queueCapacity) : m_queueCapacity(queueCapacity) {}

VerificationWorker::~VerificationWorker()
{
    stop();
}

bool VerificationWorker::trySubmit(Cancellation cancellation, std::function<void()> runCheck)
{
    std::lock_guard lock(m_mutex);
    if (m_isStopping) {
        return false;
    }
    m_queue.erase(std::remove_if(m_queue.begin(), m_queue.end(), [](const Job& job) {
        return job.cancellation->load();
    }), m_queue.end());
    if (m_queue.size() >= m_queueCapacity) {
        return false;
    }
    if (!m_thread.joinable()) {
        m_thread = std::thread(&VerificationWorker::run, this);
    }
    m_queue.push_back({std::move(cancellation), std::move(runCheck)});
    m_ready.notify_one();
    return true;
}

bool VerificationWorker::isStopped() const
{
    return m_isStopping.load();
}

void VerificationWorker::stop()
{
    std::thread thread;
    {
        std::lock_guard lock(m_mutex);
        m_isStopping = true;
        if (m_active) {
            m_active->store(true);
        }
        m_queue.clear();
        thread = std::move(m_thread);
    }
    m_ready.notify_one();
    if (thread.joinable()) {
        thread.join();
    }
}

void VerificationWorker::run()
{
    std::unique_lock lock(m_mutex);
    while (!m_isStopping) {
        m_ready.wait(lock, [this] { return m_isStopping.load() || !m_queue.empty(); });
        if (m_isStopping) {
            break;
        }
        auto job = std::move(m_queue.front());
        m_queue.pop_front();
        m_active = job.cancellation;
        lock.unlock();
        if (!job.cancellation->load()) {
            try {
                job.runCheck();
            } catch (...) {
                // The caller's deadline handles an undeliverable result.
            }
        }
        lock.lock();
        m_active.reset();
    }
}

} // namespace sb
