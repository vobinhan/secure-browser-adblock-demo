#pragma once

#include <secure_browser/browser.h>

#include <QElapsedTimer>
#include <QMainWindow>
#include <QTimer>
#include <QUrl>

#include <memory>

class QLabel;

namespace Ui {
class MainWindow;
}

class MainWindow final : public QMainWindow {
public:
    MainWindow(sb_sdk_t *sdk, const QUrl &initialUrl, bool hasAdBlockRules);
    ~MainWindow() override;

    static QUrl parseAddress(QString address);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    static void onAddressChange(const char *url, void *userData);
    QSize getViewportPixels() const;
    void setNavigationIcons();
    void pollRuntime();
    void refreshAdBlockStats();
    void setAdBlockEnabled(bool isEnabled);
    void createBrowser();
    void beginClose();
    void finishClose();

    sb_sdk_t *const m_sdk;
    const QUrl m_initialUrl;
    QString m_pageAddress;
    const std::unique_ptr<Ui::MainWindow> m_ui;
    QElapsedTimer m_startupTime;
    QTimer m_runtimeTimer;
    QTimer m_adBlockTimer;
    QLabel *m_adBlockCountLabel = nullptr;
    sb_browser_t *m_browser = nullptr;
    bool m_isClosing = false;
    bool m_isRuntimeStopped = false;
    int m_exitCode = 0;
};
