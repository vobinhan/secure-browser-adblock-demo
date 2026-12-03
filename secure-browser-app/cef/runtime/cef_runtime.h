#pragma once

#include "include/cef_app.h"
#include <string>

class CefRuntime final : public CefApp, public CefBrowserProcessHandler {
public:
    bool initialize(int argc, char** argv, const std::string& profilePath,
                    const std::string& runtimeDirectory);
    bool isReady() const;

    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override;
    void OnContextInitialized() override;
    void OnBeforeCommandLineProcessing(const CefString& processType,
                                       CefRefPtr<CefCommandLine> commandLine) override;

private:
    bool m_isReady = false;
    IMPLEMENT_REFCOUNTING(CefRuntime);
};
