#pragma once

#include <QMainWindow>
#include <memory>

class BrowserSession;
class QLabel;
class QUrl;

namespace sdk {
class AdBlock;
}

namespace Ui {
class MainWindow;
}

class MainWindow final : public QMainWindow {
public:
    MainWindow(BrowserSession& browser, const sdk::AdBlock& adBlock);
    ~MainWindow() override;

    static QUrl parseAddress(QString address);
    bool startBrowser(const QUrl& url);

protected:
    bool eventFilter(QObject* object, QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void updateAdBlockStats();
    int getPixelWidth() const;
    int getPixelHeight() const;
    BrowserSession& m_browser;
    const sdk::AdBlock& m_adBlock;
    const std::unique_ptr<Ui::MainWindow> m_ui;
    QLabel* const m_adBlockStatsLabel;
};
