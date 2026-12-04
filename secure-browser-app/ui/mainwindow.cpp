#include "mainwindow.h"
#include "cef/browser/browser_session.h"
#include "cef/sdk/adblock/adblock.h"
#include "ui_mainwindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QLabel>
#include <QSignalBlocker>
#include <QTimer>
#include <QUrl>

namespace {
constexpr int ADBLOCK_STATS_INTERVAL_MS = 200;
}

MainWindow::MainWindow(BrowserSession& browser, const sdk::AdBlock& adBlock)
    : m_browser(browser), m_adBlock(adBlock), m_ui(std::make_unique<Ui::MainWindow>()),
      m_adBlockStatsLabel(new QLabel(this)) {
    m_ui->setupUi(this);
    m_ui->browserView->setAttribute(Qt::WA_NativeWindow);
    m_ui->browserView->installEventFilter(this);

    connect(m_ui->addressEdit, &QLineEdit::returnPressed, this, [this] {
        const auto url = parseAddress(m_ui->addressEdit->text());
        if (url.isEmpty()) {
            m_ui->statusBar->showMessage(tr("Enter a valid HTTP or HTTPS URL."), 5000);
            return;
        }
        m_ui->statusBar->clearMessage();
        m_browser.navigate(url.toString(QUrl::FullyEncoded).toStdString());
    });
    connect(m_ui->backButton, &QPushButton::clicked, this, [this] { m_browser.goBack(); });
    connect(m_ui->forwardButton, &QPushButton::clicked, this, [this] { m_browser.goForward(); });
    connect(m_ui->reloadButton, &QPushButton::clicked, this, [this] { m_browser.reload(); });
    connect(m_ui->adblockButton, &QPushButton::toggled, this, [this](bool isEnabled) {
        if (!m_adBlock.setEnabled(isEnabled)) {
            const QSignalBlocker blocker(m_ui->adblockButton);
            m_ui->adblockButton->setChecked(!isEnabled);
            m_ui->statusBar->showMessage(tr("Could not change AdBlock state."), 5000);
            return;
        }
        m_ui->adblockButton->setText(isEnabled ? tr("AdBlock on") : tr("AdBlock off"));
        m_browser.reload();
    });

    m_adBlockStatsLabel->setObjectName(QStringLiteral("adblockStatsLabel"));
    m_ui->statusBar->addPermanentWidget(m_adBlockStatsLabel);
    updateAdBlockStats();
    auto* statsTimer = new QTimer(this);
    connect(statsTimer, &QTimer::timeout, this, &MainWindow::updateAdBlockStats);
    statsTimer->start(ADBLOCK_STATS_INTERVAL_MS);

    m_browser.setCallbacks({
        .onAddressChange = [this](const std::string& url) {
            m_ui->addressEdit->setText(QString::fromStdString(url));
        },
        .onLoadError = [this](const std::string& error) {
            m_ui->statusBar->showMessage(QString::fromStdString(error), 5000);
        },
        .onHistoryChange = [this](bool canGoBack, bool canGoForward) {
            m_ui->backButton->setEnabled(canGoBack);
            m_ui->forwardButton->setEnabled(canGoForward);
        },
        .onClosed = [this] { QTimer::singleShot(0, this, [this] { close(); }); },
    });
}

MainWindow::~MainWindow() = default;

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

bool MainWindow::startBrowser(const QUrl& url) {
    m_ui->browserPlaceholder->hide();
    const bool hasStarted = m_browser.start(m_ui->browserView->winId(), getPixelWidth(), getPixelHeight(),
                                           url.toString(QUrl::FullyEncoded).toStdString());
    m_ui->reloadButton->setEnabled(hasStarted);
    m_ui->adblockButton->setEnabled(hasStarted);
    return hasStarted;
}

void MainWindow::updateAdBlockStats() {
    const auto stats = m_adBlock.getStats();
    if (stats) {
        m_adBlockStatsLabel->setText(tr("Blocked: %1   Allowed: %2")
                                        .arg(stats->blocked).arg(stats->allowed));
    }
}

bool MainWindow::eventFilter(QObject* object, QEvent* event) {
    if (object == m_ui->browserView && event->type() == QEvent::Resize) {
        m_browser.resize(getPixelWidth(), getPixelHeight());
    }
    return QMainWindow::eventFilter(object, event);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (m_browser.requestClose()) {
        m_ui->adblockButton->setEnabled(false);
        event->ignore();
        return;
    }
    event->accept();
    QApplication::quit();
}

int MainWindow::getPixelWidth() const {
    const auto* view = m_ui->browserView;
    return qMax(1, qRound(view->width() * view->devicePixelRatioF()));
}

int MainWindow::getPixelHeight() const {
    const auto* view = m_ui->browserView;
    return qMax(1, qRound(view->height() * view->devicePixelRatioF()));
}
