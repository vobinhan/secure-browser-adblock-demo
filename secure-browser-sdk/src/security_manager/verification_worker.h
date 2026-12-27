#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace sb {

class VerificationWorker {
public:
    using Cancellation = std::shared_ptr<std::atomic<bool>>;

    explicit VerificationWorker(std::size_t queueCapacity);
    ~VerificationWorker();

    bool trySubmit(Cancellation cancellation, std::function<void()> runCheck);
    bool isStopped() const;
    void stop();

private:
    struct Job {
        Cancellation cancellation;
        std::function<void()> runCheck;
    };

    void run();

    const std::size_t m_queueCapacity;
    std::mutex m_mutex;
    std::condition_variable m_ready;
    std::deque<Job> m_queue;
    Cancellation m_active;
    std::atomic<bool> m_isStopping{false};
    std::thread m_thread;
};

} // namespace sb
