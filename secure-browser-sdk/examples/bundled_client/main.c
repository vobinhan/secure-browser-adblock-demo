#define _POSIX_C_SOURCE 200809L

#include <secure_browser/adblock.h>
#include <secure_browser/browser.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void wait_for_events(void) {
    const struct timespec interval = {0, 10 * 1000 * 1000};
    nanosleep(&interval, NULL);
}

static sb_status_t wait_until_ready(sb_sdk_t *sdk) {
    for (int i = 0; i < 1500; ++i) {
        int ready = 0;
        const sb_status_t status = sb_runtime_poll(sdk, &ready);
        if (status != SB_OK || ready) {
            return status;
        }
        wait_for_events();
    }
    return SB_ERROR_STATE;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s URL RULE_FILE ABSOLUTE_PROFILE_DIRECTORY\n", argv[0]);
        return 2;
    }

    /* Chromium may reuse the argv storage after initialization. */
    char *initial_url = strdup(argv[1]);
    if (!initial_url) {
        fprintf(stderr, "Could not copy the initial URL.\n");
        return 1;
    }

    sb_sdk_t *sdk = NULL;
    sb_browser_t *browser = NULL;
    int runtime_started = 0;
    const char *operation = "create SDK";
    sb_status_t status = sb_sdk_create(NULL, &sdk);
    if (status != SB_OK) goto cleanup;

    uint64_t line_error = 0;
    operation = "load AdBlock rules";
    status = sb_adblock_load_rules(sdk, argv[2], &line_error);
    if (line_error) fprintf(stderr, "Invalid rule at line %" PRIu64 "\n", line_error);
    if (status != SB_OK) goto cleanup;

    const sb_runtime_config_t runtime = {
        SB_CLIENT_SUBPROCESS, SB_CLIENT_RUNTIME_DIR, SB_CLIENT_RUNTIME_DIR "/locales", argv[3]
    };
    operation = "initialize browser runtime";
    status = sb_runtime_initialize_windowed(sdk, argc, argv, &runtime);
    if (status != SB_OK) goto cleanup;
    runtime_started = 1;

    operation = "wait for runtime";
    status = wait_until_ready(sdk);
    if (status != SB_OK) goto cleanup;

    operation = "create browser window";
    status = sb_browser_create_window(sdk, initial_url, 1000, 700, &browser);
    if (status != SB_OK) goto cleanup;

    operation = "process browser events";
    int closed = 0;
    while (!closed) {
        int ready = 0;
        status = sb_runtime_poll(sdk, &ready);
        if (status != SB_OK) goto cleanup;
        status = sb_browser_is_closed(sdk, browser, &closed);
        if (status != SB_OK) goto cleanup;
        if (!closed) wait_for_events();
    }

    sb_adblock_stats_t stats;
    if (sb_adblock_get_stats(sdk, &stats) == SB_OK) {
        printf("Blocked: %" PRIu64 "  Allowed: %" PRIu64 "\n", stats.blocked, stats.allowed);
    }
    operation = "release browser";
    status = sb_browser_release(sdk, browser);

cleanup:
    if (runtime_started) {
        const sb_status_t shutdown_status = sb_runtime_shutdown(sdk);
        if (status == SB_OK) {
            operation = "shut down runtime";
            status = shutdown_status;
        }
    }
    sb_sdk_destroy(sdk);
    free(initial_url);
    if (status != SB_OK) {
        fprintf(stderr, "Could not %s (%d)\n", operation, (int)status);
        return 1;
    }
    return 0;
}
