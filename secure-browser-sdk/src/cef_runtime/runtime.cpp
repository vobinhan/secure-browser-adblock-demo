#include "runtime.h"

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <unistd.h>

namespace sb {
namespace {
std::atomic<bool> g_hasStartedCef{false};
}

class RuntimeApp final : public CefApp, public CefBrowserProcessHandler {
public:
    explicit RuntimeApp(RuntimeMode mode) : m_mode(mode) {}

    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }

    void OnBeforeCommandLineProcessing(const CefString& processType,
                                       CefRefPtr<CefCommandLine> commandLine) override {
        if (!processType.empty()) return;
        if (m_mode == RuntimeMode::OffScreen) {
            commandLine->AppendSwitchWithValue("ozone-platform", "headless");
            commandLine->AppendSwitch("disable-gpu");
        } else if (m_mode == RuntimeMode::X11Child) {
            commandLine->AppendSwitchWithValue("ozone-platform", "x11");
        }
    }

    void OnContextInitialized() override { m_isReady = true; }
    bool isReady() const { return m_isReady; }

private:
    const RuntimeMode m_mode;
    bool m_isReady = false;
    IMPLEMENT_REFCOUNTING(RuntimeApp);
};

CefRuntime::CefRuntime() = default;
CefRuntime::~CefRuntime() = default;

sb_status_t CefRuntime::initialize(int argc, char** argv, const sb_runtime_config_t& config,
                                   RuntimeMode mode) {
    const char* paths[]{config.subprocess_path, config.resources_dir, config.locales_dir,
                        config.root_cache_path};
    for (const auto* path : paths) {
        if (!path || !std::filesystem::path(path).is_absolute()) return SB_ERROR_ARGUMENT;
    }
    const std::filesystem::path cache(config.root_cache_path);
    if (mode == RuntimeMode::X11Child) {
        const auto* display = std::getenv("DISPLAY");
        if (!display || !*display) return SB_ERROR_IO;
    }
    if (!std::filesystem::is_regular_file(config.subprocess_path) ||
        access(config.subprocess_path, X_OK) != 0 ||
        !std::filesystem::is_directory(config.resources_dir) ||
        !std::filesystem::is_directory(config.locales_dir) ||
        (std::filesystem::exists(cache) && !std::filesystem::is_directory(cache))) {
        return SB_ERROR_IO;
    }

    CefSettings settings;
    settings.command_line_args_disabled = true;
    settings.windowless_rendering_enabled = mode == RuntimeMode::OffScreen;
    CefString(&settings.browser_subprocess_path) = config.subprocess_path;
    CefString(&settings.resources_dir_path) = config.resources_dir;
    CefString(&settings.locales_dir_path) = config.locales_dir;
    CefString(&settings.root_cache_path) = config.root_cache_path;
    CefRefPtr<RuntimeApp> app = new RuntimeApp(mode);

    if (g_hasStartedCef.exchange(true)) return SB_ERROR_STATE;
    if (!CefInitialize(CefMainArgs(argc, argv), settings, app, nullptr)) return SB_ERROR_INTERNAL;

    m_thread = std::this_thread::get_id();
    m_app = app;
    m_mode = mode;
    return SB_OK;
}

sb_status_t CefRuntime::getThreadStatus() const {
    if (!m_app) return SB_ERROR_STATE;
    if (m_thread != std::this_thread::get_id()) return SB_ERROR_THREAD;
    if (m_isPumping) {
        return SB_ERROR_STATE;
    }
    return SB_OK;
}

sb_status_t CefRuntime::poll(int& isReady) {
    const auto status = getThreadStatus();
    if (status != SB_OK) return status;

    m_isPumping = true;
    CefDoMessageLoopWork();
    m_isPumping = false;
    isReady = m_app->isReady();
    return SB_OK;
}

sb_status_t CefRuntime::shutdown() {
    const auto status = getThreadStatus();
    if (status != SB_OK) return status;
    CefShutdown();
    m_app = nullptr;
    return SB_OK;
}

bool CefRuntime::isInitialized() const {
    return m_app != nullptr;
}

bool CefRuntime::isReady() const {
    return m_app && m_app->isReady();
}

RuntimeMode CefRuntime::getMode() const {
    return m_mode;
}

}
