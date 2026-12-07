#define _POSIX_C_SOURCE 200809L
#include "secure_browser/adblock.h"
#include "secure_browser/browser.h"

#include <stdio.h>
#include <time.h>

#define REQUIRE(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "line %d failed: %s\n", __LINE__, #condition); \
        goto cleanup; \
    } \
} while (0)

struct frame_state {
    int first_frame;
    int resized_frame;
    int clicked;
    int typed;
    int blocked_frame;
};

static void on_frame(const sb_frame_t* frame, void* user_data) {
    struct frame_state* state = user_data;
    if (frame->kind != SB_FRAME_VIEW || !frame->pixels || frame->width < 1 ||
        frame->height < 1 || frame->stride != (size_t)frame->width * 4) return;
    const uint8_t* pixel = frame->pixels + frame->stride * (frame->height / 2) +
                           (size_t)(frame->width / 2) * 4;
    if (pixel[0] == 0x45 && pixel[1] == 0x20 && pixel[2] == 0xb6) state->clicked = 1;
    if (pixel[0] == 0x44 && pixel[1] == 0x9b && pixel[2] == 0x0d) state->typed = 1;
    if (pixel[0] == 0xf9 && pixel[1] == 0xf7 && pixel[2] == 0xf6 && pixel[3] == 0xff) {
        state->blocked_frame = 1;
    }
    if (pixel[0] != 0xc7 || pixel[1] != 0x81 || pixel[2] != 0x27 || pixel[3] != 0xff) return;
    if (frame->width == 240 && frame->height == 160) state->first_frame = 1;
    if (frame->width == 360 && frame->height == 240) state->resized_frame = 1;
}

static int poll(sb_sdk_t* sdk, int* ready) {
    const struct timespec delay = {0, 10 * 1000 * 1000};
    nanosleep(&delay, NULL);
    return sb_runtime_poll(sdk, ready) == SB_OK;
}

int main(int argc, char** argv) {
    if (argc != 5) return 2;
    int result = 1;
    int initialized = 0;
    int ready = 0;
    sb_sdk_t* sdk = NULL;
    sb_browser_t* browser = NULL;
    struct frame_state frames = {0};
    const sb_runtime_config_t runtime = {argv[1], argv[2], argv[3], argv[4]};
    const sb_browser_config_t settings = {
        "data:text/html,%3Cbody%20style=%22background:%232781c7%22"
        "%20onclick=%22this.style.background='%23b62045'%22"
        "%20onkeydown=%22if(event.key==='x')this.style.background='%230d9b44'%22%3E"
        "%3Cinput%3E",
        {240, 160, 1.0f}, on_frame, &frames
    };

    REQUIRE(sb_sdk_create(NULL, &sdk) == SB_OK);
    FILE* rules = fopen("browser-test.rules", "w");
    REQUIRE(rules);
    fputs("block-domain 127.0.0.2\n", rules);
    REQUIRE(fclose(rules) == 0);
    REQUIRE(sb_adblock_load_rules(sdk, "browser-test.rules", NULL) == SB_OK);
    sb_runtime_config_t missing = runtime;
    missing.resources_dir = runtime.subprocess_path;  /* A file, not a directory. */
    REQUIRE(sb_runtime_initialize(sdk, argc, argv, &missing) == SB_ERROR_IO);
    REQUIRE(sb_runtime_initialize(sdk, argc, argv, &runtime) == SB_OK);
    initialized = 1;
    for (int i = 0; i < 500 && !ready; ++i) REQUIRE(poll(sdk, &ready));
    REQUIRE(ready);
    REQUIRE(sb_browser_create(sdk, &settings, &browser) == SB_OK);
    REQUIRE(sb_browser_release(sdk, browser) == SB_ERROR_STATE);
    REQUIRE(sb_runtime_shutdown(sdk) == SB_ERROR_STATE);
    for (int i = 0; i < 500 && !frames.first_frame; ++i) REQUIRE(poll(sdk, &ready));
    REQUIRE(frames.first_frame);

    const sb_viewport_t larger = {360, 240, 1.0f};
    REQUIRE(sb_browser_resize(sdk, browser, &larger) == SB_OK);
    for (int i = 0; i < 500 && !frames.resized_frame; ++i) REQUIRE(poll(sdk, &ready));
    REQUIRE(frames.resized_frame);

    const sb_mouse_event_t down = {SB_MOUSE_DOWN, SB_MOUSE_LEFT, 20, 18, SB_INPUT_LEFT_BUTTON, 1};
    const sb_mouse_event_t up = {SB_MOUSE_UP, SB_MOUSE_LEFT, 20, 18, 0, 1};
    REQUIRE(sb_browser_set_focus(sdk, browser, 1) == SB_OK);
    REQUIRE(sb_browser_send_mouse(sdk, browser, &down) == SB_OK);
    REQUIRE(sb_browser_send_mouse(sdk, browser, &up) == SB_OK);
    for (int i = 0; i < 500 && !frames.clicked; ++i) REQUIRE(poll(sdk, &ready));
    REQUIRE(frames.clicked);

    const sb_key_event_t key = {SB_KEY_DOWN, 0, 0x58, 'x'};
    REQUIRE(sb_browser_send_key(sdk, browser, &key) == SB_OK);
    for (int i = 0; i < 500 && !frames.typed; ++i) REQUIRE(poll(sdk, &ready));
    REQUIRE(frames.typed);

    sb_adblock_stats_t stats = {0, 0};
    REQUIRE(sb_browser_navigate(sdk, browser, "http://127.0.0.2:9876/") == SB_OK);
    for (int i = 0; i < 500 && (!stats.blocked || !frames.blocked_frame); ++i) {
        REQUIRE(poll(sdk, &ready));
        REQUIRE(sb_adblock_get_stats(sdk, &stats) == SB_OK);
    }
    REQUIRE(stats.blocked > 0);
    REQUIRE(frames.blocked_frame);
    const uint64_t blocked = stats.blocked;
    const uint64_t allowed = stats.allowed;
    REQUIRE(sb_adblock_set_enabled(sdk, 0) == SB_OK);
    REQUIRE(sb_browser_navigate(sdk, browser, "http://127.0.0.2:9876/disabled") == SB_OK);
    for (int i = 0; i < 500 && stats.allowed == allowed; ++i) {
        REQUIRE(poll(sdk, &ready));
        REQUIRE(sb_adblock_get_stats(sdk, &stats) == SB_OK);
    }
    REQUIRE(stats.blocked == blocked && stats.allowed > allowed);
    result = 0;

cleanup:
    if (browser) {
        int closed = 0;
        sb_browser_close(sdk, browser);
        for (int i = 0; i < 500 && !closed; ++i) {
            if (!poll(sdk, &ready) || sb_browser_is_closed(sdk, browser, &closed) != SB_OK) break;
        }
        if (sb_browser_release(sdk, browser) != SB_OK) result = 1;
    }
    if (initialized && sb_runtime_shutdown(sdk) != SB_OK) result = 1;
    sb_sdk_destroy(sdk);
    remove("browser-test.rules");
    if (!result) puts("Verified frame pixels, resize, input, AdBlock interception, toggle and close.");
    return result;
}
