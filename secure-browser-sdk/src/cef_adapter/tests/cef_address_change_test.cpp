#include "cef_adapter/cef_adapter.h"
#include "include/cef_api_hash.h"
#include "libcef_dll/ctocpp/frame_ctocpp.h"

#include <cstdio>
#include <string>
#include <vector>

#define TEST_CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1; \
        } \
    } while (false)

int main()
{
    TEST_CHECK(cef_api_hash(CEF_API_VERSION, 0));

    // These stack-owned CEF frames only need to distinguish main and child events.
    cef_frame_t mainFrame{};
    mainFrame.base.size = sizeof(mainFrame);
    mainFrame.is_main = [](cef_frame_t*) { return 1; };
    cef_frame_t childFrame{};
    childFrame.base.size = sizeof(childFrame);
    childFrame.is_main = [](cef_frame_t*) { return 0; };

    const auto main = CefFrameCToCpp::Wrap(&mainFrame);
    const auto child = CefFrameCToCpp::Wrap(&childFrame);
    CefRefPtr<sb::CefAdapter> adapter = new sb::CefAdapter({}, nullptr);
    const auto display = adapter->GetDisplayHandler();
    TEST_CHECK(display);

    const char* pageA = "https://example.test/a";
    const char* pageB = "https://example.test/b#section";
    std::vector<std::string> addresses;
    const auto recordAddress = [](const char* address, void* data) {
        static_cast<std::vector<std::string>*>(data)->emplace_back(address);
    };

    display->OnAddressChange(nullptr, main, pageA);
    adapter->setAddressCallback(recordAddress, &addresses);
    display->OnAddressChange(nullptr, child, "https://iframe.example.test/");
    display->OnAddressChange(nullptr, main, pageB);
    display->OnAddressChange(nullptr, main, pageA);
    display->OnAddressChange(nullptr, main, pageB);
    const std::vector<std::string> expected{pageA, pageB, pageA, pageB};
    TEST_CHECK(addresses == expected);

    adapter->setAddressCallback(nullptr, nullptr);
    display->OnAddressChange(nullptr, main, pageA);
    TEST_CHECK(addresses == expected);

    adapter->setAddressCallback(recordAddress, &addresses);
    TEST_CHECK(addresses.size() == 5 && addresses.back() == pageA);
    adapter->OnBeforeClose(nullptr);
    display->OnAddressChange(nullptr, main, pageB);
    TEST_CHECK(addresses.size() == 5);
    return 0;
}
