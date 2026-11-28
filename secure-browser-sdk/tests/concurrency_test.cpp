#include "secure_browser/adblock.h"
#include <atomic>
#include <cstdio>
#include <fstream>
#include <thread>
#include <vector>

int main() {
    const char* const block = "concurrent-block.txt";
    const char* const allow = "concurrent-allow.txt";
    std::ofstream(block) << "block-domain ads.example.test\n";
    std::ofstream(allow) << "allow-domain example.test\n";
    sb_sdk_t* sdk = nullptr;
    if (sb_sdk_create(nullptr, &sdk) != SB_OK ||
        sb_adblock_load_rules(sdk, block, nullptr) != SB_OK) {
        sb_sdk_destroy(sdk);
        return 1;
    }
    std::atomic<bool> failed{false};
    std::atomic<bool> start{false};
    constexpr int readers = 4;
    constexpr int requests = 5000;
    std::vector<std::thread> workers;
    for (int i = 0; i < readers; ++i) {
        workers.emplace_back([&] {
            while (!start.load()) {
                std::this_thread::yield();
            }
            const sb_request_t ad{"https://ads.example.test/banner.js", nullptr, SB_RESOURCE_SCRIPT};
            for (int n = 0; n < requests; ++n) {
                sb_decision_t decision;
                if (sb_adblock_check_request(sdk, &ad, &decision) != SB_OK ||
                    (decision != SB_DECISION_BLOCK && decision != SB_DECISION_ALLOW)) {
                    failed = true;
                }
            }
        });
    }
    start = true;
    for (int i = 0; i < 500; ++i) {
        if (sb_adblock_load_rules(sdk, i % 2 == 0 ? allow : block, nullptr) != SB_OK) {
            failed = true;
        }
        sb_adblock_set_enabled(sdk, i % 3 != 0);
    }
    for (auto& worker : workers) {
        worker.join();
    }
    sb_adblock_stats_t stats{};
    sb_adblock_get_stats(sdk, &stats);
    sb_sdk_destroy(sdk);
    std::remove(block);
    std::remove(allow);
    if (failed || stats.allowed + stats.blocked != readers * requests) {
        std::fputs("Concurrent checks or statistics failed\n", stderr);
        return 1;
    }
}
