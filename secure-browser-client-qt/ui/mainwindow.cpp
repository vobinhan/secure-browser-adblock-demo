#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include <QToolButton>

namespace {
constexpr int RUNTIME_POLL_MS = 10;
constexpr int ADBLOCK_STATS_POLL_MS = 250;
constexpr int STARTUP_TIMEOUT_MS = 15000;
constexpr int NAVIGATION_ICON_SIZE = 18;

QIcon makeNavigationIcon(const QPainterPath &shape, const QPalette &palette) {
    QIcon icon;
    for (int scale : {1, 2, 3}) {
        for (QIcon::Mode mode : {QIcon::Normal, QIcon::Disabled}) {
            auto group = QPalette::Active;
            if (mode == QIcon::Disabled) {
                group = QPalette::Disabled;
            }
            const int size = NAVIGATION_ICON_SIZE * scale;
            QPixmap pixmap(size, size);
            pixmap.setDevicePixelRatio(scale);
            pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(palette.color(group, QPalette::ButtonText), 1.65,
                                Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPath(shape);
            painter.end();
            icon.addPixmap(pixmap, mode);
        }
    }
    return icon;
}
}

MainWindow::MainWindow(sb_sdk_t *sdk, const QUrl &initialUrl, bool hasAdBlockRules)
    : m_sdk(sdk),
      m_initialUrl(initialUrl),
      m_ui(std::make_unique<Ui::MainWindow>()) {
    m_ui->setupUi(this);
    setNavigationIcons();

    m_ui->browserView->setAttribute(Qt::WA_NativeWindow);
    m_ui->browserView->setFocusPolicy(Qt::StrongFocus);
    m_ui->browserView->installEventFilter(this);
    if (initialUrl.scheme() != QStringLiteral("about")) {
        m_pageAddress = initialUrl.toDisplayString();
        m_ui->addressEdit->setText(m_pageAddress);
    }
    m_ui->statusBar->showMessage(tr("Starting Chromium…"));
    m_adBlockCountLabel = new QLabel(this);
    m_adBlockCountLabel->setObjectName(QStringLiteral("adBlockCountLabel"));
    m_ui->statusBar->addPermanentWidget(m_adBlockCountLabel);
    m_ui->adBlockSwitch->setEnabled(hasAdBlockRules);
    if (!hasAdBlockRules) {
        m_ui->adBlockSwitch->setToolTip(tr("AdBlock rules unavailable"));
    }
    refreshAdBlockStats();
    connect(m_ui->adBlockSwitch, &QCheckBox::toggled, this, &MainWindow::setAdBlockEnabled);
    connect(&m_adBlockTimer, &QTimer::timeout, this, &MainWindow::refreshAdBlockStats);
    m_adBlockTimer.start(ADBLOCK_STATS_POLL_MS);

    connect(m_ui->addressEdit, &QLineEdit::returnPressed, this, [this] {
        const auto input = m_ui->addressEdit->text();
        const auto url = parseAddress(input);
        if (url.isEmpty()) {
            m_ui->statusBar->showMessage(tr("Enter an HTTP or HTTPS URL."), 4000);
            return;
        }
        m_ui->addressEdit->setText(url.toDisplayString());
        m_ui->addressEdit->setModified(false);
        if (sb_browser_navigate(m_sdk, m_browser, url.toEncoded().constData()) != SB_OK) {
            m_ui->addressEdit->setText(input);
            m_ui->addressEdit->setModified(true);
            m_ui->statusBar->showMessage(tr("Could not navigate to the address."), 4000);
        }
    });
    connect(m_ui->addressEdit, &QLineEdit::editingFinished, this, [this] {
        if (!m_ui->addressEdit->hasFocus() && m_ui->addressEdit->isModified()) {
            m_ui->addressEdit->setText(m_pageAddress);
        }
    });
    connect(m_ui->backButton, &QToolButton::clicked, this,
            [this] { sb_browser_go_back(m_sdk, m_browser); });
    connect(m_ui->forwardButton, &QToolButton::clicked, this,
            [this] { sb_browser_go_forward(m_sdk, m_browser); });
    connect(m_ui->reloadButton, &QToolButton::clicked, this,
            [this] { sb_browser_reload(m_sdk, m_browser); });
    connect(&m_runtimeTimer, &QTimer::timeout, this, &MainWindow::pollRuntime);
    m_startupTime.start();
    m_runtimeTimer.start(RUNTIME_POLL_MS);
}

MainWindow::~MainWindow() = default;

void MainWindow::onAddressChange(const char *url, void *userData) {
    auto &window = *static_cast<MainWindow *>(userData);
    const auto address = QUrl::fromEncoded(url);
    window.m_pageAddress.clear();
    if (address != QUrl(QStringLiteral("about:blank"))) {
        window.m_pageAddress = address.toDisplayString();
    }

    auto *addressEdit = window.m_ui->addressEdit;
    if (!addressEdit->hasFocus() || !addressEdit->isModified()) {
        addressEdit->setText(window.m_pageAddress);
    }
}

void MainWindow::setNavigationIcons() {
    QPainterPath back;
    back.moveTo(8, 4);
    back.lineTo(3, 9);
    back.lineTo(8, 14);
    back.moveTo(3, 9);
    back.lineTo(15, 9);

    const QTransform mirror(-1, 0, 0, 1, NAVIGATION_ICON_SIZE, 0);
    const auto forward = mirror.map(back);
    if (isRightToLeft()) {
        m_ui->backButton->setIcon(makeNavigationIcon(forward, palette()));
        m_ui->forwardButton->setIcon(makeNavigationIcon(back, palette()));
    } else {
        m_ui->backButton->setIcon(makeNavigationIcon(back, palette()));
        m_ui->forwardButton->setIcon(makeNavigationIcon(forward, palette()));
    }

    QPainterPath reload;
    const QRectF circle(3, 3, 12, 12);
    reload.arcMoveTo(circle, -40);
    reload.arcTo(circle, -40, -317);
    const auto tip = reload.currentPosition();
    reload.moveTo(tip - QPointF(3.2, 2.5));
    reload.lineTo(tip);
    reload.lineTo(tip + QPointF(1.5, -3.7));
    m_ui->reloadButton->setIcon(makeNavigationIcon(reload, palette()));

    for (auto *button : {m_ui->backButton, m_ui->forwardButton, m_ui->reloadButton}) {
        button->setIconSize(QSize(NAVIGATION_ICON_SIZE, NAVIGATION_ICON_SIZE));
        button->setMinimumSize(28, 28);
        button->setAutoRaise(true);
    }
}

void MainWindow::refreshAdBlockStats() {
    sb_sdk_adblock_request_stats_t stats{};
    if (sb_sdk_adblock_get_request_stats(m_sdk, &stats) == SB_OK) {
        const QSignalBlocker blocker(m_ui->adBlockSwitch);
        m_ui->adBlockSwitch->setChecked(stats.enabled != 0);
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
    if (const auto addressStatus = sb_browser_set_address_callback(m_sdk, m_browser, onAddressChange, this);
        addressStatus != SB_OK) {
        qCritical("Could not subscribe to Chromium address changes (%d).", addressStatus);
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
