#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

struct _XDisplay;
namespace sdk {
class AdBlock;
}

class BrowserSession final {
public:
    struct Callbacks {
        std::function<void(const std::string&)> onAddressChange;
        std::function<void(const std::string&)> onLoadError;
        std::function<void(bool, bool)> onHistoryChange;
        std::function<void()> onClosed;
    };

    BrowserSession(_XDisplay* display, const sdk::AdBlock& adBlock);
    ~BrowserSession();

    void setCallbacks(Callbacks callbacks);
    bool start(std::uintptr_t parentWindow, int width, int height, const std::string& url);
    void resize(int width, int height);
    void navigate(const std::string& url);
    void goBack();
    void goForward();
    void reload();
    // True while Chromium is still open, including while close is pending.
    bool requestClose();

private:
    struct State;
    bool isActive() const;
    const std::unique_ptr<State> m_state;
};
