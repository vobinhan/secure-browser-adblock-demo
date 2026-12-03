#include "mainwindow.h"
#include "cef/browser/browser_session.h"
#include "cef/sdk/adblock/adblock.h"
#include "ui_mainwindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QMessageBox>
#include <QTimer>
#include <QUrl>

MainWindow::MainWindow(const sdk::AdBlock& adBlock, BrowserSession& browser)
    : m_adBlock(adBlock), m_browser(browser), m_ui(std::make_unique<Ui::MainWindow>()) {
    m_ui->setupUi(this);
    m_ui->browserView->setAttribute(Qt::WA_NativeWindow);
    m_ui->browserView->installEventFilter(this);

    connect(m_ui->addressEdit, &QLineEdit::returnPressed, this, [this] {
        auto value = m_ui->addressEdit->text().trimmed();
        if (!value.contains(QStringLiteral("://"))) {
            value.prepend(QStringLiteral("https://"));
        }
        const QUrl url(value, QUrl::StrictMode);
        if (url.isValid() && !url.host().isEmpty() &&
            (url.scheme() == "http" || url.scheme() == "https") && url.userInfo().isEmpty()) {
            navigateToUrl(url);
        } else {
            m_ui->statusLabel->setText(tr("Enter a valid HTTP or HTTPS URL."));
        }
    });
    connect(m_ui->backButton, &QToolButton::clicked, this, [this] {
        m_browser.goBack();
    });
    connect(m_ui->forwardButton, &QToolButton::clicked, this, [this] {
        m_browser.goForward();
    });
    connect(m_ui->reloadButton, &QToolButton::clicked, this, [this] {
        m_browser.reload();
    });
    connect(m_ui->adblockToggle, &QPushButton::toggled, this, [this](bool isEnabled) {
        m_adBlock.setEnabled(isEnabled);
        m_ui->adblockToggle->setText(isEnabled ? tr("AdBlock on") : tr("AdBlock off"));
        m_browser.reload();
    });
    connect(m_ui->loadRulesButton, &QToolButton::clicked, this, [this] {
        if (m_browser.isClosing()) return;
        const auto file = QFileDialog::getOpenFileName(this, tr("Load AdBlock rules"));
        if (file.isEmpty()) return;
        const auto result = m_adBlock.loadRules(QFile::encodeName(file).constData());
        if (!result.isSuccess) {
            QMessageBox::warning(this, tr("Load rules"),
                result.lineError != 0 ? tr("Invalid rule at line %1.").arg(result.lineError)
                                      : tr("Could not load this rule file."));
            return;
        }
        m_browser.reload();
    });
    m_browser.setCallbacks({
        .onAddressChange = [this](const std::string& url) {
            m_ui->addressEdit->setText(QString::fromStdString(url));
        },
        .onLoadError = [this](const std::string& error) {
            m_ui->statusLabel->setText(QString::fromStdString(error));
        },
        .onClosed = [this] {
            QTimer::singleShot(0, this, [this] { close(); });
        },
    });

    auto* refresh = new QTimer(this);
    connect(refresh, &QTimer::timeout, this, [this] {
        m_ui->blockedCountLabel->setText(tr("Blocked this session: %1").arg(m_adBlock.getBlockedCount()));
        m_ui->backButton->setEnabled(m_browser.canGoBack());
        m_ui->forwardButton->setEnabled(m_browser.canGoForward());
    });
    refresh->start(200);
}

MainWindow::~MainWindow() = default;

void MainWindow::startBrowser(const QUrl& url) {
    const auto firstUrl = url.toString(QUrl::FullyEncoded);
    if (!m_browser.start(m_ui->browserView->winId(), getPixelWidth(), getPixelHeight(),
                         firstUrl.toStdString())) {
        qCritical("CEF failed to create the browser.");
        m_exitCode = 1;
        close();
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
        event->ignore();
    } else {
        event->accept();
        QApplication::exit(m_exitCode);
    }
}

int MainWindow::getPixelWidth() const {
    const auto* view = m_ui->browserView;
    return qMax(1, qRound(view->width() * view->devicePixelRatioF()));
}

int MainWindow::getPixelHeight() const {
    const auto* view = m_ui->browserView;
    return qMax(1, qRound(view->height() * view->devicePixelRatioF()));
}

void MainWindow::navigateToUrl(const QUrl& url) {
    if (!m_browser.isClosing()) {
        m_ui->statusLabel->clear();
        m_browser.navigate(url.toString(QUrl::FullyEncoded).toStdString());
    }
}
