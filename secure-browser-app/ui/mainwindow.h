#pragma once

#include "secure_browser/browser.h"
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
    MainWindow(sb_sdk_t* sdk, const QUrl& initialUrl, const QString& rulesPath);
    ~MainWindow() override;

    static QUrl parseAddress(QString address);
    void startRuntimePump();

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    void pollRuntime();
    void startBrowser();
    QSize getBrowserPixelSize() const;
    void updateAdBlockStats();
    void beginClose();
    void finishClose();

    sb_sdk_t* const m_sdk;
    const QUrl m_initialUrl;
    const std::unique_ptr<Ui::MainWindow> m_ui;
    QLabel* const m_statsLabel;
    QTimer m_pump;
    QTimer m_statsTimer;
    QElapsedTimer m_startupTime;
    sb_browser_t* m_browser = nullptr;
    bool m_isRuntimeRunning = false;
    bool m_isClosing = false;
    int m_exitCode = 0;
};
