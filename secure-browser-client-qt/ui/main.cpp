#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <memory>

int main(int argc, char **argv) {
    if (qEnvironmentVariableIsEmpty("DISPLAY")) {
        qCritical("This client needs an X11 or XWayland display.");
        return 1;
    }
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "xcb");
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("secure_browser_qt_client"));
    if (QApplication::platformName() != QStringLiteral("xcb")) {
        qCritical("Run with QT_QPA_PLATFORM=xcb to embed Chromium.");
        return 1;
    }

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption urlOption(QStringLiteral("url"), QStringLiteral("Initial HTTP or HTTPS URL"),
                                       QStringLiteral("url"));
    const QCommandLineOption adBlockRulesOption(QStringLiteral("adblock-rules"),
                                                QStringLiteral("Load a local rule file and enable AdBlock"),
                                                QStringLiteral("path"));
    parser.addOption(urlOption);
    parser.addOption(adBlockRulesOption);
    parser.process(app);

    QUrl initialUrl;
    if (parser.isSet(urlOption)) {
        initialUrl = MainWindow::parseAddress(parser.value(urlOption));
    } else {
        initialUrl = QUrl(QStringLiteral("about:blank"));
    }
    if (initialUrl.isEmpty()) {
        qCritical("Enter a valid HTTP or HTTPS URL with --url.");
        return 2;
    }

    sb_sdk_t *handle = nullptr;
    if (const auto status = sb_sdk_create(nullptr, &handle); status != SB_OK) {
        qCritical("Could not create SDK (%d).", status);
        return 1;
    }
    const std::unique_ptr<sb_sdk_t, decltype(&sb_sdk_destroy)> sdk(handle, sb_sdk_destroy);

    const bool hasCustomRules = parser.isSet(adBlockRulesOption);
    QString rulesPath = QCoreApplication::applicationDirPath() + QStringLiteral("/adblock.rules");
    if (hasCustomRules) {
        rulesPath = parser.value(adBlockRulesOption);
    }
    const auto rulesPathUtf8 = rulesPath.toUtf8();
    const auto rulesStatus = sb_sdk_adblock_load_rules(sdk.get(), rulesPathUtf8.constData());
    const bool hasAdBlockRules = rulesStatus == SB_OK;
    if (!hasAdBlockRules) {
        if (hasCustomRules) {
            qCritical("Could not load AdBlock rules (%d).", rulesStatus);
            return 1;
        }
        qWarning("Could not load the default AdBlock rules (%d).", rulesStatus);
    }
    if (hasCustomRules) {
        if (const auto status = sb_sdk_adblock_set_enabled(sdk.get(), 1); status != SB_OK) {
            qCritical("Could not enable AdBlock (%d).", status);
            return 1;
        }
    }

    QTemporaryDir profile(QDir::tempPath() + "/secure-browser-client-XXXXXX");
    if (!profile.isValid()) {
        qCritical("Could not create Chromium profile directory.");
        return 1;
    }
    const auto profilePath = QFile::encodeName(profile.path());
    const sb_runtime_config_t config{
        SB_CLIENT_SUBPROCESS, SB_CLIENT_RUNTIME_DIR, SB_CLIENT_RUNTIME_DIR "/locales", profilePath.constData()
    };
    if (const auto status = sb_runtime_initialize_x11(sdk.get(), argc, argv, &config); status != SB_OK) {
        qCritical("Could not start the SDK runtime (%d).", status);
        return 1;
    }

    MainWindow window(sdk.get(), initialUrl, hasAdBlockRules);
    window.show();
    return app.exec();
}
