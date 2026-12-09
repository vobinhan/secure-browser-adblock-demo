#ifndef SECURE_BROWSER_ADBLOCK_H
#define SECURE_BROWSER_ADBLOCK_H
#include <stdint.h>
#include "secure_browser.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { SB_DECISION_ALLOW = 0, SB_DECISION_BLOCK = 1 } sb_decision_t;
typedef enum {
    SB_RESOURCE_OTHER = 0, SB_RESOURCE_DOCUMENT, SB_RESOURCE_SUBDOCUMENT,
    SB_RESOURCE_SCRIPT, SB_RESOURCE_IMAGE, SB_RESOURCE_STYLESHEET, SB_RESOURCE_XHR
} sb_resource_type_t;

typedef struct {
    const char* url;
    const char* source_url;  /* Optional initiator. Reserved for contextual rules. */
    sb_resource_type_t resource_type;  /* Reserved for contextual rules. */
} sb_request_t;

typedef struct { uint64_t blocked; uint64_t allowed; } sb_adblock_stats_t;

/* These operations may run concurrently with a live handle.
   Strings are borrowed for the duration of each call. Each instance has
   one active ruleset. A successful load through either entry point replaces
   that entire ruleset. An empty file clears it. A failed load leaves the
   active rules intact. line_error may be NULL and is 1-based for invalid
   lines, zero otherwise. */
SB_API sb_status_t sb_adblock_load_rules(sb_sdk_t*, const char* path, uint64_t* line_error);
SB_API sb_status_t sb_adblock_load_custom_rules(sb_sdk_t*, const char* path, uint64_t* line_error);
SB_API sb_status_t sb_adblock_check_request(sb_sdk_t*, const sb_request_t*, sb_decision_t*);
SB_API sb_status_t sb_adblock_set_enabled(sb_sdk_t*, int enabled);
/* Lifetime counters include explicit allows and bypassed requests.
   The two counters are read independently. */
SB_API sb_status_t sb_adblock_get_stats(sb_sdk_t*, sb_adblock_stats_t*);

#ifdef __cplusplus
}
#endif
#endif
