#pragma once

#include <QMainWindow>
#include <memory>

class BrowserSession;
class QUrl;
namespace sdk {
class AdBlock;
}

namespace Ui {
class MainWindow;
}

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(const sdk::AdBlock& adBlock, BrowserSession& browser);
    ~MainWindow() override;

    void startBrowser(const QUrl& url);

protected:
    bool eventFilter(QObject* object, QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    int getPixelWidth() const;
    int getPixelHeight() const;
    void navigateToUrl(const QUrl& url);

    const sdk::AdBlock& m_adBlock;
    BrowserSession& m_browser;
    const std::unique_ptr<Ui::MainWindow> m_ui;
    int m_exitCode = 0;
};
