#include <secure_browser/adblock.h>

#include <stdio.h>

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1; \
        } \
    } while (0)

int main(int argc, char** argv)
{
    CHECK(argc == 2);
    sb_sdk_t* sdk = NULL;
    CHECK(sb_sdk_create(NULL, &sdk) == SB_OK);
    sb_sdk_adblock_stats_t stats;
    CHECK(sb_sdk_adblock_get_stats(sdk, NULL) == SB_ERROR_ARGUMENT);
    CHECK(sb_sdk_adblock_get_stats(sdk, &stats) == SB_OK);
    CHECK(stats.enabled == 0 && stats.blocked_requests == 0);
    sb_sdk_adblock_request_stats_t requestStats;
    CHECK(sb_sdk_adblock_get_request_stats(NULL, &requestStats) == SB_ERROR_ARGUMENT);
    CHECK(sb_sdk_adblock_get_request_stats(sdk, NULL) == SB_ERROR_ARGUMENT);
    CHECK(sb_sdk_adblock_get_request_stats(sdk, &requestStats) == SB_OK);
    CHECK(requestStats.enabled == 0 && requestStats.blocked_requests == 0 && requestStats.allowed_requests == 0);
    CHECK(sb_sdk_adblock_load_rules(NULL, argv[1]) == SB_ERROR_ARGUMENT);
    CHECK(sb_sdk_adblock_load_rules(sdk, NULL) == SB_ERROR_ARGUMENT);
    CHECK(sb_sdk_adblock_load_rules(sdk, argv[1]) == SB_OK);

    char missing[4096];
    const int size = snprintf(missing, sizeof missing, "%s/missing.rules", argv[1]);
    CHECK(size > 0 && (size_t)size < sizeof missing);
    CHECK(sb_sdk_adblock_load_rules(sdk, missing) == SB_ERROR_IO);
    CHECK(sb_sdk_adblock_set_enabled(NULL, 1) == SB_ERROR_ARGUMENT);
    CHECK(sb_sdk_adblock_set_enabled(sdk, 2) == SB_ERROR_ARGUMENT);
    CHECK(sb_sdk_adblock_set_enabled(sdk, 1) == SB_OK);
    CHECK(sb_sdk_adblock_get_stats(sdk, &stats) == SB_OK);
    CHECK(stats.enabled == 1 && stats.blocked_requests == 0);
    CHECK(sb_sdk_adblock_get_request_stats(sdk, &requestStats) == SB_OK);
    CHECK(requestStats.enabled == 1 && requestStats.blocked_requests == 0 && requestStats.allowed_requests == 0);
    CHECK(sb_sdk_adblock_set_enabled(sdk, 0) == SB_OK);
    sb_sdk_destroy(sdk);
    return 0;
}
