#ifndef SECURE_BROWSER_ADBLOCK_H
#define SECURE_BROWSER_ADBLOCK_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && defined(SB_ADBLOCK_SHARED)
#  if defined(SB_ADBLOCK_EXPORTS)
#    define SB_ADBLOCK_API __declspec(dllexport)
#  else
#    define SB_ADBLOCK_API __declspec(dllimport)
#  endif
#elif defined(SB_ADBLOCK_EXPORTS) && defined(__GNUC__)
#  define SB_ADBLOCK_API __attribute__((visibility("default")))
#else
#  define SB_ADBLOCK_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sb_adblock sb_adblock_t;

typedef enum {
    SB_ADBLOCK_OK = 0,
    SB_ADBLOCK_ERROR_ARGUMENT = 1,
    SB_ADBLOCK_ERROR_IO = 2,
    SB_ADBLOCK_ERROR_RULE = 3,
    SB_ADBLOCK_ERROR_INTERNAL = 4
} sb_adblock_status_t;

typedef enum {
    SB_ADBLOCK_ALLOW = 0,
    SB_ADBLOCK_BLOCK = 1
} sb_adblock_decision_t;

/* Request option bits. Use zero for unknown resource or party context. */
enum {
    SB_ADBLOCK_OPT_NONE = 0,
    SB_ADBLOCK_OPT_SCRIPT = 1u << 0,
    SB_ADBLOCK_OPT_IMAGE = 1u << 1,
    SB_ADBLOCK_OPT_STYLESHEET = 1u << 2,
    SB_ADBLOCK_OPT_XHR = 1u << 3,
    SB_ADBLOCK_OPT_THIRD_PARTY = 1u << 4,
    SB_ADBLOCK_OPT_FIRST_PARTY = 1u << 5
};

typedef struct {
    uint64_t accepted_lines; /* Accepted input lines, including duplicates. */
    uint64_t ignored_lines;  /* Blank, comment, malformed or unsupported lines. */
    uint64_t blocked_domains;
    uint64_t exception_domains;
    uint64_t url_block_rules;
    uint64_t url_exception_rules;
    uint64_t css_domains;    /* Number of distinct domains with CSS selectors. */
    uint64_t global_css_rules;
} sb_adblock_rule_counts_t;

/* Creates an empty rule set. The caller owns the handle. */
SB_ADBLOCK_API sb_adblock_status_t sb_adblock_create(sb_adblock_t** adblock);
/* Accepts NULL. Stop and join all callers before destroying the handle. */
SB_ADBLOCK_API void sb_adblock_destroy(sb_adblock_t* adblock);

/* Loads a local file at a UTF-8 path. A successful load replaces the active
   rules. A failed load leaves the active rules intact. */
SB_ADBLOCK_API sb_adblock_status_t sb_adblock_load_file(sb_adblock_t* adblock, const char* path);
/* Same replacement contract as load_file. Text need not be NUL-terminated.
   Embedded NUL returns ERROR_RULE. NULL with size 0 loads an empty rule set. */
SB_ADBLOCK_API sb_adblock_status_t sb_adblock_load_text(sb_adblock_t* adblock, const char* text,
                                                     size_t size);
/* Copies counts from one immutable snapshot. Can run concurrently with loads. */
SB_ADBLOCK_API sb_adblock_status_t sb_adblock_get_rule_counts(const sb_adblock_t* adblock,
                                                            sb_adblock_rule_counts_t* counts);

/* Evaluates one HTTP(S) request using the active snapshot. The URL must have
   an ASCII hostname or dotted IPv4 address and may include a numeric port.
   Provide resource and party options as a bitmask with at most one party bit.
   On error, decision_out is set to ALLOW when supplied. Can run during reload. */
SB_ADBLOCK_API sb_adblock_status_t sb_adblock_evaluate_request(const sb_adblock_t* adblock,
                                                             const char* url, uint32_t options,
                                                             sb_adblock_decision_t* decision_out);

#ifdef __cplusplus
}
#endif
#endif
