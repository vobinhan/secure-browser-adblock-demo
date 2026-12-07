#include "secure_browser/adblock.h"

#include <inttypes.h>
#include <stdio.h>

#define REQUIRE(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "line %d failed: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

struct test_case {
    const char* url;
    sb_decision_t expected;
};

int main(void) {
    const char* path = "rules-c-test.txt";
    FILE* rules = fopen(path, "wb");
    REQUIRE(rules);
    fputs("\xEF\xBB\xBF# Demo rules\r\n"
          "block-domain ads.example.test\n"
          "allow-domain trusted.ads.example.test\n"
          "allow-url HTTPS://ADS.EXAMPLE.TEST.:443/keep.js?v=1\n"
          "block-url-prefix HTTPS://CDN.EXAMPLE.TEST.:443/assets/ads/\n"
          "block-url-prefix https://trusted.ads.example.test/banners/\n"
          "allow-url https://cdn.example.test/assets/ads/keep.js\n"
          "block-domain 127.0.0.2\n", rules);
    REQUIRE(fclose(rules) == 0);

    sb_sdk_t* sdk = NULL;
    REQUIRE(sb_sdk_create(NULL, &sdk) == SB_OK && sdk);
    uint64_t line = 99;
    REQUIRE(sb_adblock_load_rules(sdk, path, &line) == SB_OK && line == 0);
    const struct test_case cases[] = {
        {"https://Ads.Example.Test/banner.js", SB_DECISION_BLOCK},
        {"https://cdn.ads.example.test./a", SB_DECISION_BLOCK},
        {"https://a.trusted.ads.example.test/a", SB_DECISION_ALLOW},
        {"https://notads.example.test/a", SB_DECISION_ALLOW},
        {"https://ads.example.test.evil.test/a", SB_DECISION_ALLOW},
        {"https://ads.example.test/keep.js?v=1#anchor", SB_DECISION_ALLOW},
        {"https://ads.example.test/keep.js?v=2", SB_DECISION_BLOCK},
        {"https://ads.example.test:444/keep.js?v=1", SB_DECISION_BLOCK},
        {"https://example.test/ads-code.js", SB_DECISION_ALLOW},
        {"https://cdn.example.test/assets/ads/banner.js?v=1", SB_DECISION_BLOCK},
        {"https://cdn.example.test/assets/ads/", SB_DECISION_BLOCK},
        {"https://cdn.example.test/assets/ads/keep.js", SB_DECISION_ALLOW},
        {"https://cdn.example.test/assets/ads-manager/script.js", SB_DECISION_ALLOW},
        {"https://cdn.example.test:444/assets/ads/banner.js", SB_DECISION_ALLOW},
        {"https://other.cdn.example.test/assets/ads/banner.js", SB_DECISION_ALLOW},
        {"https://trusted.ads.example.test/banners/banner.js", SB_DECISION_ALLOW},
        {"http://127.0.0.2:8080/banner", SB_DECISION_BLOCK},
        {"http://127.0.0.1:8080/banner", SB_DECISION_ALLOW},
        {"http://ads.example.test@safe.example.test/", SB_DECISION_ALLOW},
        {"http://ads.example.test:99999/", SB_DECISION_ALLOW},
        {"http://ads.example.test../", SB_DECISION_ALLOW},
        {"http://[::1]/", SB_DECISION_ALLOW},
        {"file:///ads.example.test", SB_DECISION_ALLOW}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        sb_request_t request = {cases[i].url, NULL, SB_RESOURCE_SCRIPT};
        sb_decision_t decision;
        REQUIRE(sb_adblock_check_request(sdk, &request, &decision) == SB_OK);
        if (decision != cases[i].expected) {
            fprintf(stderr, "unexpected decision for %s\n", request.url);
            return 1;
        }
    }
    sb_adblock_stats_t stats = {0, 0};
    REQUIRE(sb_adblock_get_stats(sdk, &stats) == SB_OK && stats.blocked == 7 && stats.allowed == 16);
    sb_request_t ad = {"https://ads.example.test/banner.js", NULL, SB_RESOURCE_SCRIPT};
    sb_decision_t decision;
    REQUIRE(sb_adblock_set_enabled(sdk, 0) == SB_OK);
    REQUIRE(sb_adblock_check_request(sdk, &ad, &decision) == SB_OK && decision == SB_DECISION_ALLOW);
    REQUIRE(sb_adblock_set_enabled(sdk, 1) == SB_OK);

    const char* invalid_rules[] = {
        "||not-supported.example^\n",
        "block-url-prefix https://cdn.example.test/assets/ads\n"
    };
    for (size_t i = 0; i < sizeof invalid_rules / sizeof invalid_rules[0]; ++i) {
        rules = fopen(path, "wb");
        REQUIRE(rules);
        fputs("allow-domain ads.example.test\n", rules);
        fputs(invalid_rules[i], rules);
        REQUIRE(fclose(rules) == 0);
        REQUIRE(sb_adblock_load_rules(sdk, path, &line) == SB_ERROR_RULE && line == 2);
        REQUIRE(sb_adblock_check_request(sdk, &ad, &decision) == SB_OK && decision == SB_DECISION_BLOCK);
    }
    REQUIRE(remove(path) == 0);
    REQUIRE(sb_adblock_load_rules(sdk, path, &line) == SB_ERROR_IO && line == 0);
    REQUIRE(sb_adblock_check_request(sdk, NULL, &decision) == SB_ERROR_ARGUMENT &&
            decision == SB_DECISION_ALLOW);
    sb_sdk_destroy(sdk);
    return 0;
}
