#include "secure_browser/browser.h"
#include "sdk_core/sdk_instance.h"

#include <cmath>
#include <limits>

namespace {

bool isValidViewport(const sb_viewport_t* viewport) {
    return viewport && viewport->width > 0 && viewport->height > 0 &&
           std::isfinite(viewport->device_scale) && viewport->device_scale > 0 &&
           static_cast<double>(viewport->width) * viewport->device_scale < INT32_MAX &&
           static_cast<double>(viewport->height) * viewport->device_scale < INT32_MAX;
}

bool isValidChildSize(int32_t width, int32_t height) {
    return width > 0 && width <= UINT16_MAX && height > 0 && height <= UINT16_MAX;
}

sb_status_t getBrowserStatus(sb_sdk_t* sdk, sb_browser_t* browser) {
    if (!sdk || !browser) return SB_ERROR_ARGUMENT;
    const auto status = sdk->m_runtime.getThreadStatus();
    if (status != SB_OK) return status;
    if (!sdk->m_browsers.owns(browser)) {
        return SB_ERROR_ARGUMENT;
    }
    return SB_OK;
}

sb_status_t initializeRuntime(sb_sdk_t* sdk, int argc, char** argv,
                              const sb_runtime_config_t* config, sb::RuntimeMode mode) {
    if (!sdk || argc < 1 || !argv || !argv[0] || !config) return SB_ERROR_ARGUMENT;
    try {
        return sdk->m_runtime.initialize(argc, argv, *config, mode);
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

template <typename Action>
sb_status_t withBrowser(sb_sdk_t* sdk, sb_browser_t* browser, Action action) {
    const auto status = getBrowserStatus(sdk, browser);
    if (status != SB_OK) return status;
    const auto active = browser->m_adapter->getActiveBrowser();
    if (!active) return SB_ERROR_STATE;

    try {
        action(*active);
        return SB_OK;
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

uint32_t getDomKey(const sb_key_event_t& event) {
    if (event.unicode) return CEF_DOM_KEY_UNICODE_FLAG | event.unicode;
    switch (event.virtual_key) {
        case 0x08: return CEF_DOM_KEY_BACKSPACE;
        case 0x09: return CEF_DOM_KEY_TAB;
        case 0x0d: return CEF_DOM_KEY_ENTER;
        case 0x1b: return CEF_DOM_KEY_ESCAPE;
        case 0x21: return CEF_DOM_KEY_PAGE_UP;
        case 0x22: return CEF_DOM_KEY_PAGE_DOWN;
        case 0x23: return CEF_DOM_KEY_END;
        case 0x24: return CEF_DOM_KEY_HOME;
        case 0x25: return CEF_DOM_KEY_ARROW_LEFT;
        case 0x26: return CEF_DOM_KEY_ARROW_UP;
        case 0x27: return CEF_DOM_KEY_ARROW_RIGHT;
        case 0x28: return CEF_DOM_KEY_ARROW_DOWN;
        case 0x2e: return CEF_DOM_KEY_DEL;
        default: return CEF_DOM_KEY_NONE;
    }
}

}

sb_status_t sb_runtime_initialize(sb_sdk_t* sdk, int argc, char** argv,
                                  const sb_runtime_config_t* config) {
    return initializeRuntime(sdk, argc, argv, config, sb::RuntimeMode::OffScreen);
}

sb_status_t sb_runtime_initialize_windowed(sb_sdk_t* sdk, int argc, char** argv,
                                           const sb_runtime_config_t* config) {
    return initializeRuntime(sdk, argc, argv, config, sb::RuntimeMode::Windowed);
}

sb_status_t sb_runtime_initialize_x11(sb_sdk_t* sdk, int argc, char** argv,
                                     const sb_runtime_config_t* config) {
    return initializeRuntime(sdk, argc, argv, config, sb::RuntimeMode::X11Child);
}

sb_status_t sb_runtime_poll(sb_sdk_t* sdk, int* isReady) {
    if (!sdk || !isReady) return SB_ERROR_ARGUMENT;
    return sdk->m_runtime.poll(*isReady);
}

sb_status_t sb_runtime_shutdown(sb_sdk_t* sdk) {
    if (!sdk) return SB_ERROR_ARGUMENT;
    const auto status = sdk->m_runtime.getThreadStatus();
    if (status != SB_OK) return status;
    if (sdk->m_browsers.hasBrowser()) return SB_ERROR_STATE;
    sdk->m_security->stopVerification();
    return sdk->m_runtime.shutdown();
}

sb_status_t sb_browser_create(sb_sdk_t* sdk, const sb_browser_config_t* config,
                               sb_browser_t** browser) {
    if (!browser) return SB_ERROR_ARGUMENT;
    *browser = nullptr;
    if (!sdk || !config || !config->initial_url || !*config->initial_url ||
        !config->on_frame || !isValidViewport(&config->viewport)) return SB_ERROR_ARGUMENT;

    const auto status = sdk->m_runtime.getThreadStatus();
    if (status != SB_OK) return status;
    if (!sdk->m_runtime.isReady() || sdk->m_runtime.getMode() != sb::RuntimeMode::OffScreen) {
        return SB_ERROR_STATE;
    }

    try {
        return sdk->m_browsers.create(*config, browser);
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_browser_create_window(sb_sdk_t* sdk, const char* initialUrl,
                                     int32_t width, int32_t height, sb_browser_t** browser) {
    if (!browser) return SB_ERROR_ARGUMENT;
    *browser = nullptr;
    if (!sdk || !initialUrl || !*initialUrl || width <= 0 || height <= 0) return SB_ERROR_ARGUMENT;
    const auto status = sdk->m_runtime.getThreadStatus();
    if (status != SB_OK) return status;
    if (!sdk->m_runtime.isReady() || sdk->m_runtime.getMode() != sb::RuntimeMode::Windowed) {
        return SB_ERROR_STATE;
    }

    try {
        return sdk->m_browsers.createWindow(initialUrl, CefSize(width, height), browser);
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_browser_create_child(sb_sdk_t* sdk, const char* initialUrl, uintptr_t parentXid,
                                    int32_t width, int32_t height, sb_browser_t** browser) {
    if (!browser) return SB_ERROR_ARGUMENT;
    *browser = nullptr;
    if (!sdk || !initialUrl || !*initialUrl || parentXid == 0 || parentXid > UINT32_MAX ||
        !isValidChildSize(width, height)) return SB_ERROR_ARGUMENT;
    const auto status = sdk->m_runtime.getThreadStatus();
    if (status != SB_OK) return status;
    if (!sdk->m_runtime.isReady() || sdk->m_runtime.getMode() != sb::RuntimeMode::X11Child) {
        return SB_ERROR_STATE;
    }
    try {
        return sdk->m_browsers.createChild(initialUrl,
            static_cast<CefWindowHandle>(parentXid), CefSize(width, height), browser);
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_browser_resize_child(sb_sdk_t* sdk, sb_browser_t* browser, int32_t width, int32_t height) {
    if (!isValidChildSize(width, height)) return SB_ERROR_ARGUMENT;
    const auto status = getBrowserStatus(sdk, browser);
    if (status != SB_OK) return status;
    if (sdk->m_runtime.getMode() != sb::RuntimeMode::X11Child) return SB_ERROR_STATE;
    const auto active = browser->m_adapter->getActiveBrowser();
    if (!active) return SB_ERROR_STATE;
    try {
        return sdk->m_browsers.resizeChild(*active, CefSize(width, height));
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_browser_navigate(sb_sdk_t* sdk, sb_browser_t* browser, const char* url) {
    if (!url || !*url) return SB_ERROR_ARGUMENT;
    return withBrowser(sdk, browser, [url](CefBrowser& active) {
        active.GetMainFrame()->LoadURL(url);
    });
}

sb_status_t sb_browser_go_back(sb_sdk_t* sdk, sb_browser_t* browser) {
    return withBrowser(sdk, browser, [](CefBrowser& active) {
        if (active.CanGoBack()) active.GoBack();
    });
}

sb_status_t sb_browser_go_forward(sb_sdk_t* sdk, sb_browser_t* browser) {
    return withBrowser(sdk, browser, [](CefBrowser& active) {
        if (active.CanGoForward()) active.GoForward();
    });
}

sb_status_t sb_browser_reload(sb_sdk_t* sdk, sb_browser_t* browser) {
    return withBrowser(sdk, browser, [](CefBrowser& active) { active.ReloadIgnoreCache(); });
}

sb_status_t sb_browser_set_address_callback(sb_sdk_t* sdk, sb_browser_t* browser,
                                            sb_on_address_change_fn callback, void* userData) {
    return withBrowser(sdk, browser, [browser, callback, userData](CefBrowser&) {
        browser->m_adapter->setAddressCallback(callback, userData);
    });
}

sb_status_t sb_browser_resize(sb_sdk_t* sdk, sb_browser_t* browser, const sb_viewport_t* viewport) {
    if (!isValidViewport(viewport)) return SB_ERROR_ARGUMENT;
    if (sdk && sdk->m_runtime.getMode() != sb::RuntimeMode::OffScreen) return SB_ERROR_STATE;
    return withBrowser(sdk, browser, [browser, viewport](CefBrowser&) {
        browser->m_adapter->setViewport(*viewport);
    });
}

sb_status_t sb_browser_set_focus(sb_sdk_t* sdk, sb_browser_t* browser, int hasFocus) {
    return withBrowser(sdk, browser, [hasFocus](CefBrowser& active) {
        active.GetHost()->SetFocus(hasFocus != 0);
    });
}

sb_status_t sb_browser_send_mouse(sb_sdk_t* sdk, sb_browser_t* browser,
                                   const sb_mouse_event_t* event) {
    if (!event || !std::isfinite(event->x) || !std::isfinite(event->y) ||
        event->click_count < 0) return SB_ERROR_ARGUMENT;
    CefMouseInputEvent input;
    switch (event->action) {
        case SB_MOUSE_DOWN: input.type = CEF_MOUSE_EVENT_DOWN; break;
        case SB_MOUSE_UP: input.type = CEF_MOUSE_EVENT_UP; break;
        case SB_MOUSE_MOVE: input.type = CEF_MOUSE_EVENT_MOVE; break;
        case SB_MOUSE_LEAVE: input.type = CEF_MOUSE_EVENT_LEAVE; break;
        default: return SB_ERROR_ARGUMENT;
    }
    switch (event->button) {
        case SB_MOUSE_NONE: input.button = CEF_MOUSE_BUTTON_NONE; break;
        case SB_MOUSE_LEFT: input.button = CEF_MOUSE_BUTTON_LEFT; break;
        case SB_MOUSE_MIDDLE: input.button = CEF_MOUSE_BUTTON_MIDDLE; break;
        case SB_MOUSE_RIGHT: input.button = CEF_MOUSE_BUTTON_RIGHT; break;
        default: return SB_ERROR_ARGUMENT;
    }
    input.x = input.screen_x = event->x;
    input.y = input.screen_y = event->y;
    input.modifiers = event->modifiers;
    input.click_count = event->click_count;
    input.pointer_type = CEF_POINTER_TYPE_MOUSE;
    input.pointer_id = INT32_MAX;
    input.pressure = std::numeric_limits<float>::quiet_NaN();
    input.device_id = -1;
    return withBrowser(sdk, browser, [&input](CefBrowser& active) {
        active.GetHost()->SendMouseEvent(input);
    });
}

sb_status_t sb_browser_send_wheel(sb_sdk_t* sdk, sb_browser_t* browser,
                                   const sb_wheel_event_t* event) {
    if (!event || !std::isfinite(event->x) || !std::isfinite(event->y) ||
        !std::isfinite(event->delta_x) || !std::isfinite(event->delta_y)) return SB_ERROR_ARGUMENT;
    CefWheelInputEvent input;
    input.x = input.screen_x = event->x;
    input.y = input.screen_y = event->y;
    input.delta_x = event->delta_x;
    input.delta_y = event->delta_y;
    input.delta_units = CEF_GESTURE_SCROLL_PRECISE_PIXEL;
    input.modifiers = event->modifiers;
    return withBrowser(sdk, browser, [&input](CefBrowser& active) {
        active.GetHost()->SendWheelEvent(input);
    });
}

sb_status_t sb_browser_send_key(sb_sdk_t* sdk, sb_browser_t* browser, const sb_key_event_t* event) {
    if (!event || event->unicode > 0x10ffff ||
        (event->unicode >= 0xd800 && event->unicode <= 0xdfff)) return SB_ERROR_ARGUMENT;
    CefKeyboardInputEvent input;
    switch (event->action) {
        case SB_KEY_DOWN: input.type = CEF_KEY_EVENT_RAWKEYDOWN; break;
        case SB_KEY_UP: input.type = CEF_KEY_EVENT_KEYUP; break;
        case SB_KEY_CHAR: input.type = CEF_KEY_EVENT_CHAR; break;
        default: return SB_ERROR_ARGUMENT;
    }
    input.modifiers = event->modifiers;
    input.windows_key_code = event->virtual_key;
    input.dom_key = getDomKey(*event);
    if (event->unicode <= 0xffff) {
        input.text[0] = input.unmodified_text[0] = static_cast<char16_t>(event->unicode);
    } else {
        const auto offset = event->unicode - 0x10000;
        input.text[0] = input.unmodified_text[0] = static_cast<char16_t>(0xd800 + (offset >> 10));
        input.text[1] = input.unmodified_text[1] = static_cast<char16_t>(0xdc00 + (offset & 0x3ff));
    }
    return withBrowser(sdk, browser, [&input](CefBrowser& active) {
        active.GetHost()->SendKeyboardEvent(input);
    });
}

sb_status_t sb_browser_close(sb_sdk_t* sdk, sb_browser_t* browser) {
    const auto status = getBrowserStatus(sdk, browser);
    if (status != SB_OK) return status;
    browser->m_adapter->close();
    return SB_OK;
}

sb_status_t sb_browser_is_closed(sb_sdk_t* sdk, sb_browser_t* browser, int* isClosed) {
    if (!isClosed) return SB_ERROR_ARGUMENT;
    const auto status = getBrowserStatus(sdk, browser);
    if (status != SB_OK) return status;
    *isClosed = browser->m_adapter->isClosed();
    return SB_OK;
}

sb_status_t sb_browser_release(sb_sdk_t* sdk, sb_browser_t* browser) {
    const auto status = getBrowserStatus(sdk, browser);
    if (status != SB_OK) return status;
    if (!browser->m_adapter->isClosed()) return SB_ERROR_STATE;
    sdk->m_browsers.release();
    return SB_OK;
}
