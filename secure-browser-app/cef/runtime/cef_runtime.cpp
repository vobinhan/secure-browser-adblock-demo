#include "cef/runtime/cef_runtime.h"

bool CefRuntime::initialize(int argc, char** argv, const std::string& profilePath,
                            const std::string& runtimeDirectory) {
    CefSettings settings;
    settings.command_line_args_disabled = true;
    CefString(&settings.root_cache_path) = profilePath;
    CefString(&settings.resources_dir_path) = runtimeDirectory;
    CefString(&settings.locales_dir_path) = runtimeDirectory + "/locales";
    return CefInitialize(CefMainArgs(argc, argv), settings, this, nullptr);
}

bool CefRuntime::isReady() const {
    return m_isReady;
}

CefRefPtr<CefBrowserProcessHandler> CefRuntime::GetBrowserProcessHandler() {
    return this;
}

void CefRuntime::OnContextInitialized() {
    m_isReady = true;
}

void CefRuntime::OnBeforeCommandLineProcessing(const CefString& processType,
                                               CefRefPtr<CefCommandLine> commandLine) {
    if (processType.empty()) {
        commandLine->AppendSwitchWithValue("ozone-platform", "x11");
    }
}
