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
const QString demo_url = QStringLiteral("http://127.0.0.1:8765/");

class CefRuntime final : public CefApp, public CefBrowserProcessHandler {
public:
    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }
    void OnContextInitialized() override { ready = true; }
    void OnBeforeCommandLineProcessing(const CefString& process_type,
                                       CefRefPtr<CefCommandLine> command_line) override {
        if (process_type.empty()) {
            command_line->AppendSwitchWithValue("ozone-platform", "x11");
        }
    }
    bool ready = false;

private:
    IMPLEMENT_REFCOUNTING(CefRuntime);
};

class BrowserWindow final : public QMainWindow {
public:
    BrowserWindow(sb_sdk_t* sdk, Display* display, bool smoke)
        : sdk_(sdk), display_(display), smoke_(smoke), client_(new BrowserClient(sdk)) {
        setWindowTitle(QStringLiteral("Secure Browser · AdBlock"));
        resize(1100, 740);
        auto* toolbar = addToolBar(QStringLiteral("Navigation"));
        toolbar->setMovable(false);
        auto* back = toolbar->addAction(QStringLiteral("Back"));
        auto* forward = toolbar->addAction(QStringLiteral("Forward"));
        auto* reload = toolbar->addAction(QStringLiteral("Reload"));
        address_ = new QLineEdit;
        address_->setPlaceholderText(QStringLiteral("Enter a URL"));
        address_->setClearButtonEnabled(true);
        toolbar->addWidget(address_);
        toggle_ = new QPushButton(QStringLiteral("AdBlock on"));
        toggle_->setCheckable(true);
        toggle_->setChecked(true);
        toolbar->addWidget(toggle_);
        auto* load_rules = toolbar->addAction(QStringLiteral("Load rules"));
        count_ = new QLabel(QStringLiteral("  Blocked this session: 0  "));
        toolbar->addWidget(count_);
        status_ = new QLabel;
        auto* info = new QToolBar;
        info->setMovable(false);
        info->addWidget(status_);
        addToolBar(Qt::BottomToolBarArea, info);

        view_ = new QWidget;
        view_->setAttribute(Qt::WA_NativeWindow);
        view_->installEventFilter(this);
        setCentralWidget(view_);

        connect(address_, &QLineEdit::returnPressed, this, [this] {
            auto value = address_->text().trimmed();
            if (!value.contains(QStringLiteral("://"))) {
                value.prepend(QStringLiteral("https://"));
            }
            const QUrl url(value, QUrl::StrictMode);
            if (url.isValid() && !url.host().isEmpty() &&
                (url.scheme() == "http" || url.scheme() == "https") && url.userInfo().isEmpty()) {
                navigate(url);
            } else {
                status_->setText(QStringLiteral("Enter a valid HTTP or HTTPS URL."));
            }
        });
        connect(back, &QAction::triggered, this, [this] {
            if (browser_ && !closing_ && browser_->CanGoBack()) browser_->GoBack();
        });
        connect(forward, &QAction::triggered, this, [this] {
            if (browser_ && !closing_ && browser_->CanGoForward()) browser_->GoForward();
        });
        connect(reload, &QAction::triggered, this, [this] {
            if (browser_ && !closing_) browser_->ReloadIgnoreCache();
        });
        connect(toggle_, &QPushButton::toggled, this, [this](bool enabled) {
            sb_adblock_set_enabled(sdk_, enabled);
            toggle_->setText(enabled ? QStringLiteral("AdBlock on") : QStringLiteral("AdBlock off"));
            if (browser_ && !closing_ && !smoke_) browser_->ReloadIgnoreCache();
        });
        connect(load_rules, &QAction::triggered, this, [this] {
            if (closing_) return;
            const auto file = QFileDialog::getOpenFileName(this, QStringLiteral("Load AdBlock rules"));
            if (file.isEmpty()) return;
            uint64_t line = 0;
            const auto result = sb_adblock_load_rules(sdk_, QFile::encodeName(file).constData(), &line);
            if (result != SB_OK) {
                QMessageBox::warning(this, QStringLiteral("Load rules"),
                    line != 0 ? QStringLiteral("Invalid rule at line %1.").arg(line)
                              : QStringLiteral("Could not load this rule file."));
                return;
            }
            if (browser_ && !closing_) browser_->ReloadIgnoreCache();
        });
        client_->on_address = [this](const std::string& url) {
            address_->setText(QString::fromStdString(url));
        };
        client_->on_title = [this](const std::string& title) {
            if (smoke_ && title.starts_with("SB:")) {
                QTimer::singleShot(0, this, [this, title] { check_smoke(title); });
            }
        };
        client_->on_load_error = [this](const std::string& error) {
            status_->setText(QString::fromStdString(error));
        };
        client_->on_closed = [this] {
            browser_ = nullptr;
            closing_ = true;
            QTimer::singleShot(0, this, [this] { close(); });
        };

        auto* refresh = new QTimer(this);
        connect(refresh, &QTimer::timeout, this, [this, back, forward] {
            sb_adblock_stats_t stats{};
            sb_adblock_get_stats(sdk_, &stats);
            count_->setText(QStringLiteral("  Blocked this session: %1  ").arg(stats.blocked));
            back->setEnabled(browser_ && !closing_ && browser_->CanGoBack());
            forward->setEnabled(browser_ && !closing_ && browser_->CanGoForward());
        });
        refresh->start(200);
    }

    void start(const QUrl& url) {
        CefWindowInfo window;
        window.SetAsChild(static_cast<CefWindowHandle>(view_->winId()),
                          CefRect(0, 0, pixel_width(), pixel_height()));
        window.runtime_style = CEF_RUNTIME_STYLE_ALLOY;
        CefBrowserSettings settings;
        const auto first_url = smoke_ ? demo_url + QStringLiteral("?phase=on") : url.toString(QUrl::FullyEncoded);
        browser_ = CefBrowserHost::CreateBrowserSync(window, client_, first_url.toStdString(),
                                                     settings, nullptr, nullptr);
        if (!browser_) {
            qCritical("CEF failed to create the browser.");
            finish(1);
        } else if (smoke_) {
            QTimer::singleShot(25000, this, [this] {
                if (!closing_) {
                    qCritical("Smoke test timed out waiting for fixture results.");
                    finish(1);
                }
            });
        }
    }

protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        if (object == view_ && event->type() == QEvent::Resize && browser_ && !closing_) {
            const auto window = browser_->GetHost()->GetWindowHandle();
            if (window) {
                XResizeWindow(display_, window, pixel_width(), pixel_height());
                XFlush(display_);
            }
        }
        return QMainWindow::eventFilter(object, event);
    }

    void closeEvent(QCloseEvent* event) override {
        if (browser_) {
            event->ignore();
            if (!closing_) {
                closing_ = true;
                browser_->GetHost()->CloseBrowser(true);
            }
        } else {
            event->accept();
            QApplication::exit(exit_code_);
        }
    }

private:
    int pixel_width() const { return qMax(1, qRound(view_->width() * view_->devicePixelRatioF())); }
    int pixel_height() const { return qMax(1, qRound(view_->height() * view_->devicePixelRatioF())); }

    void navigate(const QUrl& url) {
        if (browser_ && !closing_) {
            status_->clear();
            browser_->GetMainFrame()->LoadURL(url.toString(QUrl::FullyEncoded).toStdString());
        }
    }

    void check_smoke(const std::string& title) {
        if (closing_) return;
        sb_adblock_stats_t stats{};
        sb_adblock_get_stats(sdk_, &stats);
        if (phase_ == 0 && title == "SB:on:content=1,ad=0,essential=1" && stats.blocked == 1) {
            qInfo("PASS AdBlock ON: content and allowlisted script executed, ad blocked");
            ++phase_;
            toggle_->click();
            navigate(QUrl(demo_url + QStringLiteral("?phase=off")));
        } else if (phase_ == 1 && title == "SB:off:content=1,ad=1,essential=1" && stats.blocked == 1) {
            qInfo("PASS AdBlock OFF: ad executed and blocked counter stayed unchanged");
            ++phase_;
            toggle_->click();
            navigate(QUrl(demo_url + QStringLiteral("?phase=on-again")));
        } else if (phase_ == 2 && title == "SB:on-again:content=1,ad=0,essential=1" && stats.blocked == 2) {
            qInfo("PASS AdBlock ON again: ad blocked and counter incremented");
            finish(0);
        } else {
            qCritical() << "Unexpected smoke result:" << QString::fromStdString(title)
                        << "blocked:" << stats.blocked;
            finish(1);
        }
    }

    void finish(int code) {
        exit_code_ = code;
        close();
    }

    sb_sdk_t* const sdk_;
    Display* const display_;
    const bool smoke_;
    CefRefPtr<BrowserClient> client_;
    CefRefPtr<CefBrowser> browser_;
    QWidget* view_ = nullptr;
    QLineEdit* address_ = nullptr;
    QPushButton* toggle_ = nullptr;
    QLabel* count_ = nullptr;
    QLabel* status_ = nullptr;
    bool closing_ = false;
    int exit_code_ = 0;
    int phase_ = 0;
};

// Keep Qt startup in its own frame so it can retain stack protection.
[[gnu::noinline]] int run_browser(int argc, char** argv, const CefRefPtr<CefRuntime>& runtime) {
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
    const QCommandLineOption start(QStringLiteral("url"), QStringLiteral("Initial website"), QStringLiteral("url"), demo_url);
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
    const auto rule_file = parser.isSet(rules) ? parser.value(rules) : directory + "/adblock.rules";
    uint64_t line = 0;
    if (sb_adblock_load_rules(sdk.get(), QFile::encodeName(rule_file).constData(), &line) != SB_OK) {
        qCritical() << "Could not load" << rule_file << "(invalid rule line, if applicable:" << line << ")";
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
        bool started = false;
        QObject::connect(&pump, &QTimer::timeout, &window, [&] {
            CefDoMessageLoopWork();
            if (runtime->ready && !started) {
                started = true;
                window.show();
                window.start(QUrl(parser.value(start)));
            }
        });
        QTimer::singleShot(15000, &window, [&] {
            if (!started) {
                qCritical("Timed out initializing CEF.");
                QApplication::exit(1);
            }
        });
        pump.start(10);
        result = app.exec();
    }
    CefShutdown();
    return result;
}
}

// Chromium resets the stack canary after a zygote fork. Helper processes
// return through this entry point with the new canary.
NO_STACK_PROTECTOR int main(int argc, char** argv) {
    CefRefPtr<CefRuntime> runtime = new CefRuntime;
    const int child_result = CefExecuteProcess(CefMainArgs(argc, argv), runtime, nullptr);
    if (child_result >= 0) {
        return child_result;
    }
    return run_browser(argc, argv, runtime);
}
