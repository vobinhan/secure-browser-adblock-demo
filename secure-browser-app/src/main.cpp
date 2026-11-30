#include "cef_bridge.h"
#include "include/base/cef_compiler_specific.h"
#include "include/cef_app.h"

#include <QApplication>
#include <QAction>
#include <QCloseEvent>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <X11/Xlib.h>
#include <memory>

namespace {
const QString DEMO_URL = QStringLiteral("http://127.0.0.1:8765/");

class CefRuntime final : public CefApp, public CefBrowserProcessHandler {
public:
    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }
    void OnContextInitialized() override { m_isReady = true; }
    void OnBeforeCommandLineProcessing(const CefString& processType,
                                       CefRefPtr<CefCommandLine> commandLine) override {
        if (processType.empty()) {
            commandLine->AppendSwitchWithValue("ozone-platform", "x11");
        }
    }
    bool m_isReady = false;

private:
    IMPLEMENT_REFCOUNTING(CefRuntime);
};

class BrowserWindow final : public QMainWindow {
public:
    BrowserWindow(sb_sdk_t* sdk, Display* display, bool isSmokeTest)
        : m_sdk(sdk), m_display(display), m_isSmokeTest(isSmokeTest), m_client(new BrowserClient(sdk)) {
        setWindowTitle(QStringLiteral("Secure Browser · AdBlock"));
        resize(1100, 740);
        auto* toolbar = addToolBar(QStringLiteral("Navigation"));
        toolbar->setMovable(false);
        auto* back = toolbar->addAction(QStringLiteral("Back"));
        auto* forward = toolbar->addAction(QStringLiteral("Forward"));
        auto* reload = toolbar->addAction(QStringLiteral("Reload"));
        m_address = new QLineEdit;
        m_address->setPlaceholderText(QStringLiteral("Enter a URL"));
        m_address->setClearButtonEnabled(true);
        toolbar->addWidget(m_address);
        m_toggle = new QPushButton(QStringLiteral("AdBlock on"));
        m_toggle->setCheckable(true);
        m_toggle->setChecked(true);
        toolbar->addWidget(m_toggle);
        auto* loadRules = toolbar->addAction(QStringLiteral("Load rules"));
        m_count = new QLabel(QStringLiteral("  Blocked this session: 0  "));
        toolbar->addWidget(m_count);
        m_status = new QLabel;
        auto* info = new QToolBar;
        info->setMovable(false);
        info->addWidget(m_status);
        addToolBar(Qt::BottomToolBarArea, info);

        m_view = new QWidget;
        m_view->setAttribute(Qt::WA_NativeWindow);
        m_view->installEventFilter(this);
        setCentralWidget(m_view);

        connect(m_address, &QLineEdit::returnPressed, this, [this] {
            auto value = m_address->text().trimmed();
            if (!value.contains(QStringLiteral("://"))) {
                value.prepend(QStringLiteral("https://"));
            }
            const QUrl url(value, QUrl::StrictMode);
            if (url.isValid() && !url.host().isEmpty() &&
                (url.scheme() == "http" || url.scheme() == "https") && url.userInfo().isEmpty()) {
                navigateToUrl(url);
            } else {
                m_status->setText(QStringLiteral("Enter a valid HTTP or HTTPS URL."));
            }
        });
        connect(back, &QAction::triggered, this, [this] {
            if (m_browser && !m_isClosing && m_browser->CanGoBack()) m_browser->GoBack();
        });
        connect(forward, &QAction::triggered, this, [this] {
            if (m_browser && !m_isClosing && m_browser->CanGoForward()) m_browser->GoForward();
        });
        connect(reload, &QAction::triggered, this, [this] {
            if (m_browser && !m_isClosing) m_browser->ReloadIgnoreCache();
        });
        connect(m_toggle, &QPushButton::toggled, this, [this](bool isEnabled) {
            sb_adblock_set_enabled(m_sdk, isEnabled);
            m_toggle->setText(isEnabled ? QStringLiteral("AdBlock on") : QStringLiteral("AdBlock off"));
            if (m_browser && !m_isClosing && !m_isSmokeTest) m_browser->ReloadIgnoreCache();
        });
        connect(loadRules, &QAction::triggered, this, [this] {
            if (m_isClosing) return;
            const auto file = QFileDialog::getOpenFileName(this, QStringLiteral("Load AdBlock rules"));
            if (file.isEmpty()) return;
            uint64_t line = 0;
            const auto result = sb_adblock_load_rules(m_sdk, QFile::encodeName(file).constData(), &line);
            if (result != SB_OK) {
                QMessageBox::warning(this, QStringLiteral("Load rules"),
                    line != 0 ? QStringLiteral("Invalid rule at line %1.").arg(line)
                              : QStringLiteral("Could not load this rule file."));
                return;
            }
            if (m_browser && !m_isClosing) m_browser->ReloadIgnoreCache();
        });
        m_client->m_onAddressChange = [this](const std::string& url) {
            m_address->setText(QString::fromStdString(url));
        };
        m_client->m_onTitleChange = [this](const std::string& title) {
            if (m_isSmokeTest && title.starts_with("SB:")) {
                QTimer::singleShot(0, this, [this, title] { checkSmokeResult(title); });
            }
        };
        m_client->m_onLoadError = [this](const std::string& error) {
            m_status->setText(QString::fromStdString(error));
        };
        m_client->m_onClosed = [this] {
            m_browser = nullptr;
            m_isClosing = true;
            QTimer::singleShot(0, this, [this] { close(); });
        };

        auto* refresh = new QTimer(this);
        connect(refresh, &QTimer::timeout, this, [this, back, forward] {
            sb_adblock_stats_t stats{};
            sb_adblock_get_stats(m_sdk, &stats);
            m_count->setText(QStringLiteral("  Blocked this session: %1  ").arg(stats.blocked));
            back->setEnabled(m_browser && !m_isClosing && m_browser->CanGoBack());
            forward->setEnabled(m_browser && !m_isClosing && m_browser->CanGoForward());
        });
        refresh->start(200);
    }

    void startBrowser(const QUrl& url) {
        CefWindowInfo window;
        window.SetAsChild(static_cast<CefWindowHandle>(m_view->winId()),
                          CefRect(0, 0, getPixelWidth(), getPixelHeight()));
        window.runtime_style = CEF_RUNTIME_STYLE_ALLOY;
        CefBrowserSettings settings;
        const auto firstUrl = m_isSmokeTest ? DEMO_URL + QStringLiteral("?phase=on") : url.toString(QUrl::FullyEncoded);
        m_browser = CefBrowserHost::CreateBrowserSync(window, m_client, firstUrl.toStdString(),
                                                     settings, nullptr, nullptr);
        if (!m_browser) {
            qCritical("CEF failed to create the browser.");
            finishRun(1);
        } else if (m_isSmokeTest) {
            QTimer::singleShot(25000, this, [this] {
                if (!m_isClosing) {
                    qCritical("Smoke test timed out waiting for fixture results.");
                    finishRun(1);
                }
            });
        }
    }

protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        if (object == m_view && event->type() == QEvent::Resize && m_browser && !m_isClosing) {
            const auto window = m_browser->GetHost()->GetWindowHandle();
            if (window) {
                XResizeWindow(m_display, window, getPixelWidth(), getPixelHeight());
                XFlush(m_display);
            }
        }
        return QMainWindow::eventFilter(object, event);
    }

    void closeEvent(QCloseEvent* event) override {
        if (m_browser) {
            event->ignore();
            if (!m_isClosing) {
                m_isClosing = true;
                m_browser->GetHost()->CloseBrowser(true);
            }
        } else {
            event->accept();
            QApplication::exit(m_exitCode);
        }
    }

private:
    int getPixelWidth() const { return qMax(1, qRound(m_view->width() * m_view->devicePixelRatioF())); }
    int getPixelHeight() const { return qMax(1, qRound(m_view->height() * m_view->devicePixelRatioF())); }

    void navigateToUrl(const QUrl& url) {
        if (m_browser && !m_isClosing) {
            m_status->clear();
            m_browser->GetMainFrame()->LoadURL(url.toString(QUrl::FullyEncoded).toStdString());
        }
    }

    void checkSmokeResult(const std::string& title) {
        if (m_isClosing) return;
        sb_adblock_stats_t stats{};
        sb_adblock_get_stats(m_sdk, &stats);
        if (m_smokePhase == 0 && title == "SB:on:content=1,ad=0,essential=1" && stats.blocked == 1) {
            qInfo("PASS AdBlock ON: content and allowlisted script executed, ad blocked");
            ++m_smokePhase;
            m_toggle->click();
            navigateToUrl(QUrl(DEMO_URL + QStringLiteral("?phase=off")));
        } else if (m_smokePhase == 1 && title == "SB:off:content=1,ad=1,essential=1" && stats.blocked == 1) {
            qInfo("PASS AdBlock OFF: ad executed and blocked counter stayed unchanged");
            ++m_smokePhase;
            m_toggle->click();
            navigateToUrl(QUrl(DEMO_URL + QStringLiteral("?phase=on-again")));
        } else if (m_smokePhase == 2 && title == "SB:on-again:content=1,ad=0,essential=1" && stats.blocked == 2) {
            qInfo("PASS AdBlock ON again: ad blocked and counter incremented");
            finishRun(0);
        } else {
            qCritical() << "Unexpected smoke result:" << QString::fromStdString(title)
                        << "blocked:" << stats.blocked;
            finishRun(1);
        }
    }

    void finishRun(int code) {
        m_exitCode = code;
        close();
    }

    sb_sdk_t* const m_sdk;
    Display* const m_display;
    const bool m_isSmokeTest;
    CefRefPtr<BrowserClient> m_client;
    CefRefPtr<CefBrowser> m_browser;
    QWidget* m_view = nullptr;
    QLineEdit* m_address = nullptr;
    QPushButton* m_toggle = nullptr;
    QLabel* m_count = nullptr;
    QLabel* m_status = nullptr;
    bool m_isClosing = false;
    int m_exitCode = 0;
    int m_smokePhase = 0;
};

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
    const QCommandLineOption start(QStringLiteral("url"), QStringLiteral("Initial website"), QStringLiteral("url"), DEMO_URL);
    const QCommandLineOption smoke(QStringLiteral("smoke-test"), QStringLiteral("Run the local fixture and exit"));
    parser.addOptions({rules, start, smoke});
    parser.process(app);

    auto* x11 = app.nativeInterface<QNativeInterface::QX11Application>();
    if (!x11 || !x11->display()) {
        qCritical("An X11 display and the Qt xcb platform plugin are required.");
        return 2;
    }
    sb_sdk_t* handle = nullptr;
    if (sb_sdk_create(nullptr, &handle) != SB_OK) {
        qCritical("Could not initialize the AdBlock SDK.");
        return 1;
    }
    std::unique_ptr<sb_sdk_t, decltype(&sb_sdk_destroy)> sdk(handle, sb_sdk_destroy);
    const auto directory = QApplication::applicationDirPath();
    const auto ruleFile = parser.isSet(rules) ? parser.value(rules) : directory + "/adblock.rules";
    uint64_t line = 0;
    if (sb_adblock_load_rules(sdk.get(), QFile::encodeName(ruleFile).constData(), &line) != SB_OK) {
        qCritical() << "Could not load" << ruleFile << "(invalid rule line, if applicable:" << line << ")";
        return 2;
    }

    QTemporaryDir profile(QDir::tempPath() + "/secure-browser-demo-XXXXXX");
    if (!profile.isValid()) {
        qCritical("Could not create the temporary browser profile.");
        return 1;
    }
    CefSettings settings;
    settings.command_line_args_disabled = true;
    CefString(&settings.root_cache_path) = profile.path().toStdString();
    CefString(&settings.resources_dir_path) = directory.toStdString();
    CefString(&settings.locales_dir_path) = (directory + "/locales").toStdString();
    if (!CefInitialize(CefMainArgs(argc, argv), settings, runtime, nullptr)) {
        return CefGetExitCode();
    }

    int result;
    {
        BrowserWindow window(sdk.get(), x11->display(), parser.isSet(smoke));
        QTimer pump;
        pump.setTimerType(Qt::PreciseTimer);
        bool hasStarted = false;
        QObject::connect(&pump, &QTimer::timeout, &window, [&] {
            CefDoMessageLoopWork();
            if (runtime->m_isReady && !hasStarted) {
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
    // Request adapters borrow the SDK handle until CEF has shut down.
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
