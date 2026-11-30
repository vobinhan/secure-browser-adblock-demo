#include "secure_browser/adblock.h"
#include <atomic>
#include <cstdio>
#include <fstream>
#include <thread>
#include <vector>

int main() {
    const char* const BLOCK_RULE_FILE = "concurrent-block.txt";
    const char* const ALLOW_RULE_FILE = "concurrent-allow.txt";
    std::ofstream(BLOCK_RULE_FILE) << "block-domain ads.example.test\n";
    std::ofstream(ALLOW_RULE_FILE) << "allow-domain example.test\n";
    sb_sdk_t* sdk = nullptr;
    if (sb_sdk_create(nullptr, &sdk) != SB_OK ||
        sb_adblock_load_rules(sdk, BLOCK_RULE_FILE, nullptr) != SB_OK) {
        sb_sdk_destroy(sdk);
        return 1;
    }
    std::atomic<bool> hasFailed{false};
    std::atomic<bool> hasStarted{false};
    constexpr int READER_COUNT = 4;
    constexpr int REQUESTS_PER_READER = 5000;
    std::vector<std::thread> workers;
    for (int i = 0; i < READER_COUNT; ++i) {
        workers.emplace_back([&] {
            while (!hasStarted.load()) {
                std::this_thread::yield();
            }
            const sb_request_t ad{"https://ads.example.test/banner.js", nullptr, SB_RESOURCE_SCRIPT};
            for (int n = 0; n < REQUESTS_PER_READER; ++n) {
                sb_decision_t decision;
                if (sb_adblock_check_request(sdk, &ad, &decision) != SB_OK ||
                    (decision != SB_DECISION_BLOCK && decision != SB_DECISION_ALLOW)) {
                    hasFailed = true;
                }
            }
        });
    }
    hasStarted = true;
    for (int i = 0; i < 500; ++i) {
        if (sb_adblock_load_rules(sdk, i % 2 == 0 ? ALLOW_RULE_FILE : BLOCK_RULE_FILE, nullptr) != SB_OK) {
            hasFailed = true;
        }
        sb_adblock_set_enabled(sdk, i % 3 != 0);
    }
    for (auto& worker : workers) {
        worker.join();
    }
    sb_adblock_stats_t stats{};
    sb_adblock_get_stats(sdk, &stats);
    sb_sdk_destroy(sdk);
    std::remove(BLOCK_RULE_FILE);
    std::remove(ALLOW_RULE_FILE);
    if (hasFailed || stats.allowed + stats.blocked != READER_COUNT * REQUESTS_PER_READER) {
        std::fputs("Concurrent checks or statistics failed\n", stderr);
        return 1;
    }
}
