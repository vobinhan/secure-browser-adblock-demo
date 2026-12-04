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

// Keep Qt startup in a separate frame with normal stack protection.
[[gnu::noinline]] int runBrowser(int argc, char** argv, const CefRefPtr<CefRuntime>& runtime) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "xcb");
    }
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("secure_browser_demo"));
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Qt/CEF browser demo"));
    parser.addHelpOption();
    const QCommandLineOption start(QStringLiteral("url"), QStringLiteral("Initial HTTP or HTTPS URL"),
                                   QStringLiteral("url"));
    const QCommandLineOption rules(QStringLiteral("rules"), QStringLiteral("AdBlock rules file"),
                                   QStringLiteral("path"));
    parser.addOptions({start, rules});
    parser.process(app);
    const auto initialUrl = parser.isSet(start) ? MainWindow::parseAddress(parser.value(start))
                                               : QUrl(DEFAULT_URL);
    if (initialUrl.isEmpty()) {
        qCritical("Enter a valid HTTP or HTTPS URL with --url.");
        return 2;
    }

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
    const auto runtimeDirectory = QApplication::applicationDirPath();
    const auto ruleFile = parser.isSet(rules) ? parser.value(rules) : runtimeDirectory + "/adblock.rules";
    const auto ruleResult = adBlock.loadRules(QFile::encodeName(ruleFile).constData());
    if (!ruleResult.isSuccess) {
        auto message = qCritical().noquote();
        message << "Could not load AdBlock rules from" << ruleFile;
        if (ruleResult.lineError != 0) {
            message << QStringLiteral("(invalid rule at line %1)").arg(ruleResult.lineError);
        }
        return 2;
    }

    QTemporaryDir profile(QDir::tempPath() + "/secure-browser-demo-XXXXXX");
    if (!profile.isValid()) {
        qCritical("Could not create the temporary browser profile.");
        return 1;
    }
    if (!runtime->initialize(argc, argv, profile.path().toStdString(), runtimeDirectory.toStdString())) {
        return CefGetExitCode();
    }

    int result;
    {
        BrowserSession browser(x11->display(), adBlock);
        MainWindow window(browser, adBlock);
        QTimer pump;
        pump.setTimerType(Qt::PreciseTimer);
        bool hasStarted = false;
        QObject::connect(&pump, &QTimer::timeout, &window, [&] {
            CefDoMessageLoopWork();
            if (runtime->isReady() && !hasStarted) {
                hasStarted = true;
                window.show();
                if (!window.startBrowser(initialUrl)) {
                    qCritical("CEF failed to create the browser.");
                    QApplication::exit(1);
                }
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
    // SDK session outlives CEF and any pending resource callbacks.
    CefShutdown();
    return result;
}
}

int main(int argc, char** argv) {
    CefRefPtr<CefRuntime> runtime = new CefRuntime;
    const int childResult = CefExecuteProcess(CefMainArgs(argc, argv), runtime, nullptr);
    if (childResult >= 0) {
        return childResult;
    }
    return runBrowser(argc, argv, runtime);
}
