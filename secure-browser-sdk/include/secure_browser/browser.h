#ifndef SECURE_BROWSER_BROWSER_H
#define SECURE_BROWSER_BROWSER_H

#include "secure_browser.h"
#include "adblock.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sb_browser sb_browser_t;

typedef struct {
    const char* subprocess_path;
    const char* resources_dir;
    const char* locales_dir;
    const char* root_cache_path;
} sb_runtime_config_t;

typedef struct {
    int32_t width;
    int32_t height;
    float device_scale;
} sb_viewport_t;

typedef enum {
    SB_FRAME_VIEW,
    SB_FRAME_POPUP,
    SB_FRAME_POPUP_HIDDEN
} sb_frame_kind_t;

typedef struct {
    /* BGRA bytes from CEF. NULL for SB_FRAME_POPUP_HIDDEN. */
    const uint8_t* pixels;
    int32_t width;
    int32_t height;
    size_t stride;
    float device_scale;
    sb_frame_kind_t kind;
    int32_t x;
    int32_t y;
} sb_frame_t;

/* Frame data is borrowed until this callback returns. x/y are logical coordinates
   for popup placement. The callback runs on the host's UI thread. Copy the frame
   before retaining it. Queue SDK browser operations outside the callback.
   C++ implementations of this callback must not throw. */
typedef void (*sb_on_frame_fn)(const sb_frame_t* frame, void* user_data);

/* url is NUL-terminated UTF-8, borrowed until the callback returns.
   This runs on the host UI thread. Queue SDK browser operations outside
   the callback and keep C++ exceptions inside the host callback. */
typedef void (*sb_on_address_change_fn)(const char* url, void* user_data);

typedef struct {
    const char* initial_url;
    sb_viewport_t viewport;
    sb_on_frame_fn on_frame;
    void* user_data;
} sb_browser_config_t;

typedef enum {
    SB_MOUSE_DOWN, SB_MOUSE_UP, SB_MOUSE_MOVE, SB_MOUSE_LEAVE
} sb_mouse_action_t;
typedef enum {
    SB_MOUSE_NONE, SB_MOUSE_LEFT, SB_MOUSE_MIDDLE, SB_MOUSE_RIGHT
} sb_mouse_button_t;

typedef enum {
    SB_INPUT_SHIFT = 1 << 1,
    SB_INPUT_CONTROL = 1 << 2,
    SB_INPUT_ALT = 1 << 3,
    SB_INPUT_LEFT_BUTTON = 1 << 4,
    SB_INPUT_MIDDLE_BUTTON = 1 << 5,
    SB_INPUT_RIGHT_BUTTON = 1 << 6,
    SB_INPUT_META = 1 << 7,
    SB_INPUT_KEYPAD = 1 << 9,
    SB_INPUT_REPEAT = 1 << 13
} sb_input_flag_t;

typedef struct {
    sb_mouse_action_t action;
    sb_mouse_button_t button;
    float x;
    float y;
    uint32_t modifiers;
    int32_t click_count;
} sb_mouse_event_t;

typedef struct {
    float x;
    float y;
    float delta_x;
    float delta_y;
    uint32_t modifiers;
} sb_wheel_event_t;

typedef enum {
    SB_KEY_DOWN, SB_KEY_UP, SB_KEY_CHAR
} sb_key_action_t;

typedef struct {
    sb_key_action_t action;
    uint32_t modifiers;
    int32_t virtual_key;  /* Windows virtual-key number or zero if unknown. */
    uint32_t unicode;    /* Unicode scalar value or zero. Use SB_KEY_CHAR for text insertion. */
} sb_key_event_t;

/* Initialize once per process, on the host main thread. Paths are absolute.
   Call all runtime/browser functions on the same thread. Check is_ready
   when polling regularly from the host event loop before creating a browser. */
SB_API sb_status_t sb_runtime_initialize(sb_sdk_t*, int argc, char** argv,
                                        const sb_runtime_config_t*);
/* Initialize CEF for a separate native browser window. Requires a display server. */
SB_API sb_status_t sb_runtime_initialize_windowed(sb_sdk_t*, int argc, char** argv,
                                                 const sb_runtime_config_t*);
/* Initialize CEF on the X server selected by DISPLAY for native child windows. */
SB_API sb_status_t sb_runtime_initialize_x11(sb_sdk_t*, int argc, char** argv,
                                           const sb_runtime_config_t*);
SB_API sb_status_t sb_runtime_poll(sb_sdk_t*, int* is_ready);
/* Release all browser handles before shutdown. Destroy the SDK afterward. */
SB_API sb_status_t sb_runtime_shutdown(sb_sdk_t*);

/* The MVP manages one browser. user_data must remain valid until the browser
   is closed. Viewport and pointer/wheel coordinates use logical pixels. */
SB_API sb_status_t sb_browser_create(sb_sdk_t*, const sb_browser_config_t*, sb_browser_t**);
/* Create a CEF-owned top-level window in a windowed runtime. Size is in logical pixels. */
SB_API sb_status_t sb_browser_create_window(sb_sdk_t*, const char* initial_url,
                                            int32_t width, int32_t height, sb_browser_t**);
/* Embed in a host-owned X11 window on the same display. Keep the parent alive
   until sb_browser_is_closed reports closure. Sizes are X11 device pixels. */
SB_API sb_status_t sb_browser_create_child(sb_sdk_t*, const char* initial_url, uintptr_t parent_xid,
                                          int32_t width, int32_t height, sb_browser_t**);
SB_API sb_status_t sb_browser_resize_child(sb_sdk_t*, sb_browser_t*, int32_t width, int32_t height);
SB_API sb_status_t sb_browser_navigate(sb_sdk_t*, sb_browser_t*, const char* url);
SB_API sb_status_t sb_browser_go_back(sb_sdk_t*, sb_browser_t*);
SB_API sb_status_t sb_browser_go_forward(sb_sdk_t*, sb_browser_t*);
SB_API sb_status_t sb_browser_reload(sb_sdk_t*, sb_browser_t*);
/* Watch main-frame address changes. Registration also delivers the last
   reported address if available. Pass NULL to unregister. Keep user_data
   valid while registered and until the browser closes or callback is removed. */
SB_API sb_status_t sb_browser_set_address_callback(sb_sdk_t*, sb_browser_t*,
                                                   sb_on_address_change_fn, void* user_data);
/* Set the host-controlled viewport of an off-screen browser. */
SB_API sb_status_t sb_browser_resize(sb_sdk_t*, sb_browser_t*, const sb_viewport_t*);
SB_API sb_status_t sb_browser_set_focus(sb_sdk_t*, sb_browser_t*, int has_focus);
SB_API sb_status_t sb_browser_send_mouse(sb_sdk_t*, sb_browser_t*, const sb_mouse_event_t*);
SB_API sb_status_t sb_browser_send_wheel(sb_sdk_t*, sb_browser_t*, const sb_wheel_event_t*);
SB_API sb_status_t sb_browser_send_key(sb_sdk_t*, sb_browser_t*, const sb_key_event_t*);
/* Close asynchronously, keep pumping until is_closed is true, then release. */
SB_API sb_status_t sb_browser_close(sb_sdk_t*, sb_browser_t*);
SB_API sb_status_t sb_browser_is_closed(sb_sdk_t*, sb_browser_t*, int* is_closed);
SB_API sb_status_t sb_browser_release(sb_sdk_t*, sb_browser_t*);

#ifdef __cplusplus
}
#endif
#endif
