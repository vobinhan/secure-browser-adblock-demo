#pragma once

#include "secure_browser/browser.h"
#include "include/cef_app.h"
#include <thread>

namespace sb {

class RuntimeApp;

enum class RuntimeMode { OffScreen, Windowed, X11Child };

class CefRuntime {
public:
    CefRuntime();
    ~CefRuntime();

    sb_status_t initialize(int argc, char** argv, const sb_runtime_config_t& config,
                           RuntimeMode mode);
    sb_status_t poll(int& isReady);
    sb_status_t shutdown();
    sb_status_t getThreadStatus() const;
    bool isInitialized() const;
    bool isReady() const;
    RuntimeMode getMode() const;

private:
    CefRefPtr<RuntimeApp> m_app;
    std::thread::id m_thread;
    bool m_isPumping = false;
    RuntimeMode m_mode = RuntimeMode::OffScreen;
};

}
