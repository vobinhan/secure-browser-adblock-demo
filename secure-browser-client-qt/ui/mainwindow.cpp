#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QEvent>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>

namespace {
constexpr int RUNTIME_POLL_MS = 10;
constexpr int ADBLOCK_STATS_POLL_MS = 250;
constexpr int STARTUP_TIMEOUT_MS = 15000;
}

MainWindow::MainWindow(sb_sdk_t *sdk, const QUrl &initialUrl, bool hasAdBlockRules)
    : m_sdk(sdk),
      m_initialUrl(initialUrl),
      m_ui(std::make_unique<Ui::MainWindow>()) {
    m_ui->setupUi(this);
    m_ui->browserView->setAttribute(Qt::WA_NativeWindow);
    m_ui->browserView->setFocusPolicy(Qt::StrongFocus);
    m_ui->browserView->installEventFilter(this);
    if (initialUrl.scheme() != QStringLiteral("about")) {
        m_ui->addressEdit->setText(initialUrl.toDisplayString());
    }
    m_ui->statusBar->showMessage(tr("Starting Chromium…"));
    m_adBlockCountLabel = new QLabel(this);
    m_adBlockCountLabel->setObjectName(QStringLiteral("adBlockCountLabel"));
    m_ui->statusBar->addPermanentWidget(m_adBlockCountLabel);
    m_ui->adBlockButton->setEnabled(hasAdBlockRules);
    if (!hasAdBlockRules) {
        m_ui->adBlockButton->setToolTip(tr("AdBlock rules unavailable"));
    }
    refreshAdBlockStats();
    connect(m_ui->adBlockButton, &QPushButton::toggled, this, &MainWindow::setAdBlockEnabled);
    connect(&m_adBlockTimer, &QTimer::timeout, this, &MainWindow::refreshAdBlockStats);
    m_adBlockTimer.start(ADBLOCK_STATS_POLL_MS);

    connect(m_ui->addressEdit, &QLineEdit::returnPressed, this, [this] {
        const auto url = parseAddress(m_ui->addressEdit->text());
        if (url.isEmpty()) {
            m_ui->statusBar->showMessage(tr("Enter an HTTP or HTTPS URL."), 4000);
            return;
        }
        if (sb_browser_navigate(m_sdk, m_browser, url.toEncoded().constData()) == SB_OK) {
            m_ui->addressEdit->setText(url.toDisplayString());
        }
    });
    connect(m_ui->backButton, &QPushButton::clicked, this,
            [this] { sb_browser_go_back(m_sdk, m_browser); });
    connect(m_ui->forwardButton, &QPushButton::clicked, this,
            [this] { sb_browser_go_forward(m_sdk, m_browser); });
    connect(m_ui->reloadButton, &QPushButton::clicked, this,
            [this] { sb_browser_reload(m_sdk, m_browser); });
    connect(&m_runtimeTimer, &QTimer::timeout, this, &MainWindow::pollRuntime);
    m_startupTime.start();
    m_runtimeTimer.start(RUNTIME_POLL_MS);
}

MainWindow::~MainWindow() = default;

void MainWindow::refreshAdBlockStats() {
    sb_sdk_adblock_request_stats_t stats{};
    if (sb_sdk_adblock_get_request_stats(m_sdk, &stats) == SB_OK) {
        const QSignalBlocker blocker(m_ui->adBlockButton);
        m_ui->adBlockButton->setChecked(stats.enabled != 0);
        if (stats.enabled) {
            m_ui->adBlockButton->setText(tr("AdBlock ON"));
        } else {
            m_ui->adBlockButton->setText(tr("AdBlock OFF"));
        }
        m_adBlockCountLabel->setText(tr("Blocked requests: %L1 | Allowed requests: %L2")
                                        .arg(qulonglong(stats.blocked_requests))
                                        .arg(qulonglong(stats.allowed_requests)));
    }
}

void MainWindow::setAdBlockEnabled(bool isEnabled) {
    const auto status = sb_sdk_adblock_set_enabled(m_sdk, isEnabled);
    refreshAdBlockStats();
    if (status != SB_OK) {
        m_ui->statusBar->showMessage(tr("Could not change AdBlock state."), 4000);
        return;
    }
    if (m_browser && sb_browser_reload(m_sdk, m_browser) != SB_OK) {
        m_ui->statusBar->showMessage(tr("Could not reload the page."), 4000);
    }
}

QUrl MainWindow::parseAddress(QString address) {
    address = address.trimmed();
    if (!address.contains(QStringLiteral("://"))) {
        address.prepend(QStringLiteral("https://"));
    }
    const QUrl url(address, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
        (url.scheme() != QStringLiteral("http") && url.scheme() != QStringLiteral("https"))) {
        return {};
    }
    return url;
}

QSize MainWindow::getViewportPixels() const {
    const auto scale = m_ui->browserView->devicePixelRatioF();
    return {qMax(1, qRound(m_ui->browserView->width() * scale)),
            qMax(1, qRound(m_ui->browserView->height() * scale))};
}

bool MainWindow::eventFilter(QObject *object, QEvent *event) {
    if (object == m_ui->browserView && m_browser && !m_isClosing) {
        if (event->type() == QEvent::Resize
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
            || event->type() == QEvent::DevicePixelRatioChange
#endif
        ) {
            const auto size = getViewportPixels();
            sb_browser_resize_child(m_sdk, m_browser, size.width(), size.height());
        } else if (event->type() == QEvent::FocusIn) {
            sb_browser_set_focus(m_sdk, m_browser, 1);
        }
    }
    return QMainWindow::eventFilter(object, event);
}

void MainWindow::pollRuntime() {
    int isReady = 0;
    if (const auto status = sb_runtime_poll(m_sdk, &isReady); status != SB_OK) {
        qCritical("Could not poll Chromium (%d).", status);
        QApplication::exit(1);
        return;
    }

    if (m_isClosing) {
        finishClose();
    } else if (m_browser) {
        int isClosed = 0;
        if (sb_browser_is_closed(m_sdk, m_browser, &isClosed) == SB_OK && isClosed) {
            beginClose();
        }
    } else if (isReady) {
        createBrowser();
    } else if (m_startupTime.elapsed() >= STARTUP_TIMEOUT_MS) {
        qCritical("Timed out waiting for Chromium.");
        m_exitCode = 1;
        beginClose();
    }
}

void MainWindow::createBrowser() {
    const auto url = m_initialUrl.toEncoded();
    const auto size = getViewportPixels();
    const auto parent = static_cast<uintptr_t>(m_ui->browserView->winId());
    const auto status = sb_browser_create_child(m_sdk, url.constData(), parent, size.width(),
                                                size.height(), &m_browser);
    if (status != SB_OK) {
        qCritical("Could not embed Chromium (%d).", status);
        m_exitCode = 1;
        beginClose();
        return;
    }
    m_ui->navigationBar->setEnabled(true);
    m_ui->statusBar->clearMessage();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (m_isRuntimeStopped) {
        event->accept();
        return;
    }
    event->ignore();
    if (!m_isClosing) beginClose();
}

void MainWindow::beginClose() {
    m_isClosing = true;
    m_ui->navigationBar->setEnabled(false);
    m_adBlockTimer.stop();
    if (m_browser) sb_browser_close(m_sdk, m_browser);
}

void MainWindow::finishClose() {
    if (m_browser) {
        int isClosed = 0;
        if (sb_browser_is_closed(m_sdk, m_browser, &isClosed) != SB_OK || !isClosed) return;
        if (sb_browser_release(m_sdk, m_browser) != SB_OK) return;
        m_browser = nullptr;
    }
    if (sb_runtime_shutdown(m_sdk) != SB_OK) return;
    m_isRuntimeStopped = true;
    m_runtimeTimer.stop();
    close();
    QApplication::exit(m_exitCode);
}
