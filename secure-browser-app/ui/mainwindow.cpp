#include "mainwindow.h"
#include "secure_browser/adblock.h"
#include "ui_mainwindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QEvent>
#include <QLabel>
#include <QSignalBlocker>

namespace {
constexpr int PUMP_INTERVAL_MS = 10;
constexpr int STATS_INTERVAL_MS = 200;
constexpr int STARTUP_TIMEOUT_MS = 15000;
}

MainWindow::MainWindow(sb_sdk_t* sdk, const QUrl& initialUrl, const QString& rulesPath)
    : m_sdk(sdk), m_initialUrl(initialUrl), m_ui(std::make_unique<Ui::MainWindow>()),
      m_statsLabel(new QLabel(this)) {
    m_ui->setupUi(this);
    m_ui->browserView->setAttribute(Qt::WA_NativeWindow);
    m_ui->browserView->setFocusPolicy(Qt::StrongFocus);
    m_ui->browserView->installEventFilter(this);
    m_ui->addressEdit->setText(initialUrl.toDisplayString());
    m_ui->addressEdit->setEnabled(false);
    m_ui->statusBar->showMessage(tr("Starting Chromium…"));
    m_statsLabel->setObjectName(QStringLiteral("adblockStatsLabel"));
    m_statsLabel->setToolTip(tr("AdBlock rules file: %1\nCounters are cumulative until the app is closed.")
                                 .arg(rulesPath).toHtmlEscaped().replace(QStringLiteral("\n"), QStringLiteral("<br>")));
    m_ui->statusBar->addPermanentWidget(m_statsLabel);
    updateAdBlockStats();

    connect(m_ui->addressEdit, &QLineEdit::returnPressed, this, [this] {
        const auto url = parseAddress(m_ui->addressEdit->text());
        if (url.isEmpty()) {
            m_ui->statusBar->showMessage(tr("Enter a valid HTTP or HTTPS URL."), 5000);
            return;
        }
        const auto encoded = url.toEncoded();
        if (sb_browser_navigate(m_sdk, m_browser, encoded.constData()) == SB_OK) {
            m_ui->addressEdit->setText(url.toDisplayString());
            m_ui->statusBar->clearMessage();
        }
    });
    connect(m_ui->backButton, &QPushButton::clicked, this,
            [this] { sb_browser_go_back(m_sdk, m_browser); });
    connect(m_ui->forwardButton, &QPushButton::clicked, this,
            [this] { sb_browser_go_forward(m_sdk, m_browser); });
    connect(m_ui->reloadButton, &QPushButton::clicked, this,
            [this] { sb_browser_reload(m_sdk, m_browser); });
    connect(m_ui->adblockButton, &QPushButton::toggled, this, [this](bool isEnabled) {
        if (sb_adblock_set_enabled(m_sdk, isEnabled) != SB_OK) {
            const QSignalBlocker blocker(m_ui->adblockButton);
            m_ui->adblockButton->setChecked(!isEnabled);
            m_ui->statusBar->showMessage(tr("Could not change AdBlock state."), 5000);
            return;
        }
        m_ui->adblockButton->setText(isEnabled ? tr("AdBlock on") : tr("AdBlock off"));
        sb_browser_reload(m_sdk, m_browser);
    });

    m_pump.setTimerType(Qt::PreciseTimer);
    connect(&m_pump, &QTimer::timeout, this, &MainWindow::pollRuntime);
    connect(&m_statsTimer, &QTimer::timeout, this, &MainWindow::updateAdBlockStats);
}

MainWindow::~MainWindow() = default;

QUrl MainWindow::parseAddress(QString address) {
    address = address.trimmed();
    if (!address.contains(QStringLiteral("://"))) address.prepend(QStringLiteral("https://"));
    const QUrl url(address, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
        (url.scheme() != QStringLiteral("http") && url.scheme() != QStringLiteral("https"))) return {};
    return url;
}

void MainWindow::startRuntimePump() {
    m_isRuntimeRunning = true;
    m_startupTime.start();
    m_pump.start(PUMP_INTERVAL_MS);
}

void MainWindow::pollRuntime() {
    int isReady = 0;
    if (sb_runtime_poll(m_sdk, &isReady) != SB_OK) {
        qCritical("Could not process Chromium events.");
        QApplication::exit(1);
        return;
    }

    if (m_isClosing) {
        finishClose();
    } else if (m_browser) {
        int isClosed = 0;
        if (sb_browser_is_closed(m_sdk, m_browser, &isClosed) == SB_OK && isClosed) beginClose();
    } else if (isReady) {
        startBrowser();
    } else if (!isReady && m_startupTime.elapsed() > STARTUP_TIMEOUT_MS) {
        qCritical("Timed out waiting for Chromium.");
        m_exitCode = 1;
        beginClose();
    }
}

void MainWindow::startBrowser() {
    const auto url = m_initialUrl.toEncoded();
    const auto size = getBrowserPixelSize();
    const auto parent = static_cast<uintptr_t>(m_ui->browserView->winId());
    if (sb_browser_create_child(m_sdk, url.constData(), parent, size.width(), size.height(),
                                &m_browser) != SB_OK) {
        qCritical("Could not embed the Chromium window.");
        m_exitCode = 1;
        beginClose();
        return;
    }

    m_ui->addressEdit->setEnabled(true);
    m_ui->backButton->setEnabled(true);
    m_ui->forwardButton->setEnabled(true);
    m_ui->reloadButton->setEnabled(true);
    m_ui->adblockButton->setEnabled(true);
    m_ui->statusBar->clearMessage();
    m_statsTimer.start(STATS_INTERVAL_MS);
}

QSize MainWindow::getBrowserPixelSize() const {
    const auto scale = m_ui->browserView->devicePixelRatioF();
    return {qMax(1, qRound(m_ui->browserView->width() * scale)),
            qMax(1, qRound(m_ui->browserView->height() * scale))};
}

bool MainWindow::eventFilter(QObject* object, QEvent* event) {
    if (m_browser && !m_isClosing && object == m_ui->browserView) {
        if (event->type() == QEvent::Resize
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
            || event->type() == QEvent::DevicePixelRatioChange
#endif
        ) {
            const auto size = getBrowserPixelSize();
            sb_browser_resize_child(m_sdk, m_browser, size.width(), size.height());
        } else if (event->type() == QEvent::FocusIn) {
            sb_browser_set_focus(m_sdk, m_browser, 1);
        }
    }
    return QMainWindow::eventFilter(object, event);
}

void MainWindow::updateAdBlockStats() {
    sb_adblock_stats_t stats{};
    if (sb_adblock_get_stats(m_sdk, &stats) == SB_OK) {
        m_statsLabel->setText(tr("Blocked: %1   Allowed: %2").arg(stats.blocked).arg(stats.allowed));
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!m_isRuntimeRunning) {
        event->accept();
        return;
    }

    event->ignore();
    if (!m_isClosing) beginClose();
}

void MainWindow::beginClose() {
    m_isClosing = true;
    m_statsTimer.stop();
    m_ui->centralWidget->setEnabled(false);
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
    m_isRuntimeRunning = false;
    m_pump.stop();
    close();
    QApplication::exit(m_exitCode);
}
