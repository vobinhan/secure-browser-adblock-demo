#include "mainwindow.h"
#include "secure_browser/adblock.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

int main(int argc, char** argv) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "xcb");
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("secure_browser_demo"));
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Qt browser using the Secure Browser SDK"));
    parser.addHelpOption();
    const QCommandLineOption urlOption(QStringLiteral("url"), QStringLiteral("Initial HTTP or HTTPS URL"),
                                        QStringLiteral("url"));
    const QCommandLineOption rulesOption(QStringLiteral("rules"), QStringLiteral("AdBlock rules file"),
                                          QStringLiteral("path"));
    parser.addOptions({urlOption, rulesOption});
    parser.process(app);

    if (QApplication::platformName() != QStringLiteral("xcb") || qEnvironmentVariableIsEmpty("DISPLAY")) {
        qCritical("Chromium embedding requires Qt xcb and an X11 or XWayland display.");
        return 2;
    }

    const auto url = parser.isSet(urlOption) ? MainWindow::parseAddress(parser.value(urlOption))
                                             : QUrl(QStringLiteral("about:blank"));
    if (url.isEmpty()) {
        qCritical("Enter a valid HTTP or HTTPS URL with --url.");
        return 2;
    }

    sb_sdk_t* handle = nullptr;
    if (sb_sdk_create(nullptr, &handle) != SB_OK) {
        qCritical("Could not create the Secure Browser SDK.");
        return 1;
    }
    const std::unique_ptr<sb_sdk_t, decltype(&sb_sdk_destroy)> sdk(handle, sb_sdk_destroy);
    const auto runtimeDir = QApplication::applicationDirPath();
    const auto rulesPath = QFileInfo(parser.isSet(rulesOption) ? parser.value(rulesOption)
                                                              : runtimeDir + "/adblock.rules").absoluteFilePath();
    const auto rules = QFile::encodeName(rulesPath);
    uint64_t lineError = 0;
    if (const auto status = sb_adblock_load_rules(sdk.get(), rules.constData(), &lineError); status != SB_OK) {
        if (lineError) qCritical("Invalid AdBlock rule in %s at line %llu.", rules.constData(),
                                 static_cast<unsigned long long>(lineError));
        else qCritical("Could not load AdBlock rules from %s (SDK status %d).", rules.constData(), status);
        return 2;
    }

    QTemporaryDir profile(QDir::tempPath() + "/secure-browser-app-XXXXXX");
    if (!profile.isValid()) {
        qCritical("Could not create the browser profile directory.");
        return 1;
    }
    const auto subprocess = QFile::encodeName(runtimeDir + "/secure_browser_subprocess");
    const auto resources = QFile::encodeName(runtimeDir);
    const auto locales = QFile::encodeName(runtimeDir + "/locales");
    const auto cache = QFile::encodeName(profile.path());
    const sb_runtime_config_t config{subprocess.constData(), resources.constData(), locales.constData(), cache.constData()};
    if (const auto status = sb_runtime_initialize_x11(sdk.get(), argc, argv, &config); status != SB_OK) {
        qCritical("Could not initialize the browser runtime (SDK status %d).", status);
        return 1;
    }

    MainWindow window(sdk.get(), url, rulesPath);
    window.show();
    window.startRuntimePump();
    return app.exec();
}
