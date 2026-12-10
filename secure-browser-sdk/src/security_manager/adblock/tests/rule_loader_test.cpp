#include "rule_loader.h"
#include "rule_matcher.h"

#include <atomic>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

void check(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

class FailingBuffer final : public std::streambuf {
public:
    FailingBuffer()
    {
        setg(m_rule.data(), m_rule.data(), m_rule.data() + m_rule.size());
    }

protected:
    int_type underflow() override
    {
        throw std::ios_base::failure("simulated stream read error");
    }

private:
    std::string m_rule = "||failed.example.com^\n";
};

} // namespace

int main()
{
    using namespace sb::adblock;

    AdBlockLoader loader;
    std::istringstream rules(
        "||Ads.Example^\n"
        "@@||safe.example\n"
        "/banner/ads$script,third-party\n"
        "||cdn.example^$image,stylesheet\n"
        "@@/banner/safe$xmlhttprequest,~third-party\n"
        "VNEXPRESS.NET, dantri.com.vn##.ads\n"
        "##.global\n"
        "example.com,##.rejected\n"
        "@@/wrong$script,\n");
    check(loader.loadFromStream(rules) == LoadResult::OK, "valid stream");
    const auto original = loader.getStorage();
    check(original->acceptedLines == 7 && original->ignoredLines == 2, "line counts");
    check(original->blockedDomains.count("ads.example") == 1, "normalized blocked domain");
    check(original->exceptionDomains.count("safe.example") == 1, "domain exception");
    check(original->urlBlockRules.size() == 2, "stored block URL patterns");
    check(original->urlBlockRules[0].pattern == "/banner/ads", "URL split at options");
    check(original->urlBlockRules[0].options == (OPT_SCRIPT | OPT_THIRD_PARTY), "resource and party flags");
    check(original->urlBlockRules[1].pattern == "cdn.example" &&
          original->urlBlockRules[1].isDomainAnchor, "restricted domain keeps its anchor and normalized host");
    check(original->urlBlockRules[1].options == (OPT_IMAGE | OPT_STYLESHEET), "multiple resource flags");
    check(original->urlExceptionRules.size() == 1, "stored URL exception");
    check(original->urlExceptionRules[0].pattern == "/banner/safe", "exception marker removed");
    check(original->urlExceptionRules[0].options == (OPT_XHR | OPT_FIRST_PARTY), "first-party flags");
    check(original->cssHidingRules.size() == 2, "atomic CSS domain list validation");
    check(original->cssHidingRules.at("vnexpress.net").front() == ".ads", "selector for first domain");
    check(original->cssHidingRules.at("dantri.com.vn").front() == ".ads", "selector for second domain");
    check(original->globalCssRules.size() == 1 && original->globalCssRules[0] == ".global", "global selector");

    FailingBuffer buffer;
    std::istream failingStream(&buffer);
    check(loader.loadFromStream(failingStream) == LoadResult::IO_ERROR, "stream read failure");
    check(loader.getStorage() == original, "stream failure preserves prior snapshot");

    std::atomic<bool> isReady{false};
    std::atomic<bool> isDone{false};
    std::atomic<bool> isConsistent{true};
    std::thread reader([&] {
        isReady.store(true);
        while (!isDone.load()) {
            const auto snapshot = loader.getStorage();
            const AdBlockMatcher matcher(*snapshot);
            const bool isOriginalBlocked = matcher.shouldBlock({"https://ads.example/ad.js", "ads.example", 0});
            const bool isNewBlocked = matcher.shouldBlock({"https://new.example/ad.js", "new.example", 0});
            if (isOriginalBlocked != (snapshot == original) || isOriginalBlocked == isNewBlocked) {
                isConsistent.store(false);
            }
            if (snapshot != original &&
                (snapshot->acceptedLines != 2 || snapshot->blockedDomains.count("new.example") != 1 ||
                 snapshot->globalCssRules.size() != 1)) {
                isConsistent.store(false);
            }
        }
    });
    while (!isReady.load()) {
        std::this_thread::yield();
    }
    bool isReloadSuccessful = true;
    for (int i = 0; i < 100; ++i) {
        std::istringstream replacement("||new.example^\n##.new\n");
        if (loader.loadFromStream(replacement) != LoadResult::OK) {
            isReloadSuccessful = false;
            break;
        }
    }
    isDone.store(true);
    reader.join();
    check(isReloadSuccessful && isConsistent.load(), "reload only exposes complete snapshots");
    check(loader.getStorage()->blockedDomains.count("ads.example") == 0, "reload replaces older rules");
    check(original->blockedDomains.count("ads.example") == 1, "held snapshot survives reload");
    const AdBlockMatcher originalMatcher(*original);
    check(originalMatcher.shouldBlock({"https://ads.example/", "ads.example", 0}),
          "held snapshot still matches after reload");
}
