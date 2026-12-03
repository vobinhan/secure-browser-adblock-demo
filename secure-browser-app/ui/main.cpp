#include "cef/browser/browser_session.h"
#include "cef/runtime/cef_runtime.h"
#include "cef/sdk/session.h"
#include "include/base/cef_compiler_specific.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

namespace {
const QString DEFAULT_URL = QStringLiteral("about:blank");

// Keep Qt startup in its own frame so it can retain stack protection.
[[gnu::noinline]] int runBrowser(int argc, char** argv, const CefRefPtr<CefRuntime>& runtime) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "xcb");
    }
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("secure_browser_demo"));
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Qt/CEF AdBlock demo"));
    parser.addHelpOption();
    const QCommandLineOption rules(QStringLiteral("rules"), QStringLiteral("AdBlock rules file"), QStringLiteral("path"));
    const QCommandLineOption start(QStringLiteral("url"), QStringLiteral("Initial website"), QStringLiteral("url"), DEFAULT_URL);
    parser.addOptions({rules, start});
    parser.process(app);

    auto* x11 = app.nativeInterface<QNativeInterface::QX11Application>();
    if (!x11 || !x11->display()) {
        qCritical("An X11 display and the Qt xcb platform plugin are required.");
        return 2;
    }
    const sdk::Session sdkSession;
    if (!sdkSession.isValid()) {
        qCritical("Could not initialize the AdBlock SDK.");
        return 1;
    }
    const auto& adBlock = sdkSession.getAdBlock();
    const auto directory = QApplication::applicationDirPath();
    const auto ruleFile = parser.isSet(rules) ? parser.value(rules) : directory + "/adblock.rules";
    const auto rulesResult = adBlock.loadRules(QFile::encodeName(ruleFile).constData());
    if (!rulesResult.isSuccess) {
        qCritical() << "Could not load" << ruleFile << "(invalid rule line, if applicable:"
                    << rulesResult.lineError << ")";
        return 2;
    }

    QTemporaryDir profile(QDir::tempPath() + "/secure-browser-demo-XXXXXX");
    if (!profile.isValid()) {
        qCritical("Could not create the temporary browser profile.");
        return 1;
    }
    if (!runtime->initialize(argc, argv, profile.path().toStdString(), directory.toStdString())) {
        return CefGetExitCode();
    }

    int result;
    {
        BrowserSession browser(adBlock, x11->display());
        MainWindow window(adBlock, browser);
        QTimer pump;
        pump.setTimerType(Qt::PreciseTimer);
        bool hasStarted = false;
        QObject::connect(&pump, &QTimer::timeout, &window, [&] {
            CefDoMessageLoopWork();
            if (runtime->isReady() && !hasStarted) {
                hasStarted = true;
                window.show();
                window.startBrowser(QUrl(parser.value(start)));
            }
        });
        QTimer::singleShot(15000, &window, [&] {
            if (!hasStarted) {
                qCritical("Timed out initializing CEF.");
                QApplication::exit(1);
            }
        });
        pump.start(10);
        result = app.exec();
    }
    // CEF callbacks can use AdBlock until shutdown completes.
    CefShutdown();
    return result;
}
}

// Chromium resets the stack canary after a zygote fork. Helper processes
// return through this entry point with the new canary.
NO_STACK_PROTECTOR int main(int argc, char** argv) {
    CefRefPtr<CefRuntime> runtime = new CefRuntime;
    const int childResult = CefExecuteProcess(CefMainArgs(argc, argv), runtime, nullptr);
    if (childResult >= 0) {
        return childResult;
    }
    return runBrowser(argc, argv, runtime);
}
