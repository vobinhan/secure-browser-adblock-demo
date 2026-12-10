#ifndef SECURE_BROWSER_SDK_ADBLOCK_H
#define SECURE_BROWSER_SDK_ADBLOCK_H

#include "secure_browser.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* AdBlock starts disabled. Load a local rule file and enable filtering for
   this SDK instance. Use enabled=0 to pause filtering without unloading rules.
   Call from the host thread. Both functions can be called before CEF starts.
   Failed loads keep the previous rules. Invalid text returns SB_ERROR_ARGUMENT. */
SB_API sb_status_t sb_sdk_adblock_load_rules(sb_sdk_t*, const char* path);
SB_API sb_status_t sb_sdk_adblock_set_enabled(sb_sdk_t*, int enabled);

typedef struct {
    uint64_t blocked_requests;
    int enabled;
} sb_sdk_adblock_stats_t;

/* Read the current toggle and cumulative blocked request count for this SDK
   instance. Loading rules or toggling AdBlock does not reset the count. */
SB_API sb_status_t sb_sdk_adblock_get_stats(const sb_sdk_t*, sb_sdk_adblock_stats_t* stats);

typedef struct {
    uint64_t blocked_requests;
    uint64_t allowed_requests;
    int enabled;
} sb_sdk_adblock_request_stats_t;

/* Read cumulative resource decisions for this SDK instance. Allowed includes
   requests that continue with AdBlock disabled. These counters report filtering
   decisions, independent of whether a resource finishes loading. */
SB_API sb_status_t sb_sdk_adblock_get_request_stats(const sb_sdk_t*, sb_sdk_adblock_request_stats_t* stats);

#ifdef __cplusplus
}
#endif
#endif
