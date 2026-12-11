#include "cef_adapter/cef_adapter.h"
#include "sdk_core/sdk_instance.h"
#include "include/cef_api_hash.h"

#include <cstdio>
#include <sstream>

#define TEST_CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1; \
        } \
    } while (false)

int main()
{
    // Configure the API before creating a CEF request without a browser process.
    TEST_CHECK(cef_api_hash(CEF_API_VERSION, 0));
    sb_sdk_t* handle = nullptr;
    TEST_CHECK(sb_sdk_create(nullptr, &handle) == SB_OK);
    std::unique_ptr<sb_sdk_t, decltype(&sb_sdk_destroy)> sdk(handle, sb_sdk_destroy);
    auto security = sdk->m_security;
    std::istringstream rules(
        "||blocked.example^\n"
        "@@/keep\n"
        "||cross.example^$third-party\n"
        "||first.example^$~third-party\n");
    TEST_CHECK(security->loadAdBlockRules(rules) == sb::adblock::LoadResult::OK);

    auto request = CefRequest::Create();
    TEST_CHECK(request);
    CefRefPtr<sb::CefAdapter> adapter = new sb::CefAdapter({}, security);
    auto requestHandler = adapter->GetRequestHandler();
    TEST_CHECK(requestHandler);

    bool disableDefaultHandling = false;
    const auto resourceHandler = requestHandler->GetResourceRequestHandler(
        nullptr, nullptr, request, false, false, "https://first.example", disableDefaultHandling);
    TEST_CHECK(resourceHandler && !disableDefaultHandling);

    request->SetURL("https://blocked.example/ad");
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, request, nullptr) == RV_CONTINUE);
    sb_sdk_adblock_request_stats_t requestStats{};
    TEST_CHECK(sb_sdk_adblock_get_request_stats(sdk.get(), &requestStats) == SB_OK);
    TEST_CHECK(requestStats.allowed_requests == 1 && requestStats.blocked_requests == 0 && requestStats.enabled == 0);

    security->setAdBlockEnabled(true);
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, request, nullptr) == RV_CANCEL);

    request->SetURL("https://blocked.example/keep");
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, request, nullptr) == RV_CONTINUE);

    request->SetURL("https://cross.example/ad");
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, request, nullptr) == RV_CONTINUE);
    request->SetHeaderByName("Sec-Fetch-Site", "cross-site", true);
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, request, nullptr) == RV_CANCEL);
    request->SetHeaderByName("Sec-Fetch-Site", "same-site", true);
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, request, nullptr) == RV_CONTINUE);

    request->SetHeaderMap({});
    request->SetURL("https://first.example/ad");
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, request, nullptr) == RV_CANCEL);
    request->SetURL("file:///tmp/file");
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, request, nullptr) == RV_CONTINUE);
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, nullptr, nullptr) == RV_CONTINUE);
    sb_sdk_adblock_stats_t stats{};
    TEST_CHECK(sb_sdk_adblock_get_stats(sdk.get(), &stats) == SB_OK);
    TEST_CHECK(stats.blocked_requests == 3 && stats.enabled == 1);
    TEST_CHECK(sb_sdk_adblock_get_request_stats(sdk.get(), &requestStats) == SB_OK);
    TEST_CHECK(requestStats.allowed_requests == 5 && requestStats.blocked_requests == 3 && requestStats.enabled == 1);
    std::istringstream replacement("||blocked.example^\n");
    TEST_CHECK(security->loadAdBlockRules(replacement) == sb::adblock::LoadResult::OK);
    TEST_CHECK(sb_sdk_adblock_set_enabled(sdk.get(), 0) == SB_OK);
    TEST_CHECK(sb_sdk_adblock_get_stats(sdk.get(), &stats) == SB_OK);
    TEST_CHECK(stats.blocked_requests == 3 && stats.enabled == 0);
    TEST_CHECK(sb_sdk_adblock_get_request_stats(sdk.get(), &requestStats) == SB_OK);
    TEST_CHECK(requestStats.allowed_requests == 5 && requestStats.blocked_requests == 3 && requestStats.enabled == 0);
    TEST_CHECK(sb_sdk_adblock_set_enabled(sdk.get(), 1) == SB_OK);

    TEST_CHECK(adapter->GetResourceRequestHandler(nullptr, nullptr, request, false, false, {},
                                             disableDefaultHandling) != resourceHandler);
    requestHandler = nullptr;
    adapter = nullptr;
    sdk.reset();
    security.reset();
    request->SetURL("https://blocked.example/ad");
    TEST_CHECK(resourceHandler->OnBeforeResourceLoad(nullptr, nullptr, request, nullptr) == RV_CANCEL);
    return 0;
}
