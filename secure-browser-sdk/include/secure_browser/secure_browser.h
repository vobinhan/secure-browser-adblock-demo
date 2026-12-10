#ifndef SECURE_BROWSER_H
#define SECURE_BROWSER_H

#if defined(_WIN32) && defined(SB_SHARED)
#  if defined(SB_EXPORTS)
#    define SB_API __declspec(dllexport)
#  else
#    define SB_API __declspec(dllimport)
#  endif
#elif defined(SB_EXPORTS) && defined(__GNUC__)
#  define SB_API __attribute__((visibility("default")))
#else
#  define SB_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sb_sdk sb_sdk_t;
typedef enum {
    SB_OK = 0,
    SB_ERROR_ARGUMENT = 1,
    SB_ERROR_IO = 2,
    /* Value 3 was used by the v1 AdBlock API. */
    SB_ERROR_INTERNAL = 4,
    SB_ERROR_STATE = 5,
    SB_ERROR_THREAD = 6
} sb_status_t;

typedef struct {
    int reserved;
} sb_sdk_config_t;

/* Pass NULL or a zero-initialized config. The caller owns the handle. */
SB_API sb_status_t sb_sdk_create(const sb_sdk_config_t* config, sb_sdk_t** sdk);
/* Stop and join all callers before destroying. Shut down the browser runtime
   first if it was started. Accepts NULL. */
SB_API void sb_sdk_destroy(sb_sdk_t* sdk);
SB_API const char* sb_sdk_version(void);

#ifdef __cplusplus
}
#endif
#endif
