#include "security_manager_adapter.h"

#include <cstdio>
#include <sstream>

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1; \
        } \
    } while (false)

int main(int argc, char** argv)
{
    using sb::RequestParty;
    using sb::ResourceDecision;
    using sb::ResourceRequest;
    using sb::ResourceType;
    using sb::adblock::LoadResult;

    CHECK(argc == 2);
    sb::SecurityManagerAdapter manager;
    CHECK(manager.loadAdBlockRules(argv[1]) == LoadResult::OK);

    const ResourceRequest blockedDomain{"https://sub.doubleclick.net/ad.js"};
    const ResourceRequest blockedScript{
        "https://site.test/banner/ads_popup.js", ResourceType::SCRIPT, RequestParty::THIRD_PARTY
    };
    CHECK(manager.checkResourceRequest(blockedDomain) == ResourceDecision::ALLOW);

    manager.setAdBlockEnabled(true);
    CHECK(manager.checkResourceRequest(blockedDomain) == ResourceDecision::BLOCK);
    CHECK(manager.checkResourceRequest(blockedScript) == ResourceDecision::BLOCK);
    CHECK(manager.checkResourceRequest({blockedScript.url, ResourceType::SCRIPT, RequestParty::FIRST_PARTY}) ==
          ResourceDecision::ALLOW);
    CHECK(manager.checkResourceRequest({blockedScript.url, ResourceType::SCRIPT}) == ResourceDecision::ALLOW);
    CHECK(manager.checkResourceRequest({"https://doubleclick.net/banner/safe_script.js", ResourceType::SCRIPT}) ==
          ResourceDecision::ALLOW);
    CHECK(manager.checkResourceRequest({"https://example.com/banner/ads_popup.js", ResourceType::SCRIPT,
                                        RequestParty::THIRD_PARTY}) == ResourceDecision::ALLOW);
    CHECK(manager.checkResourceRequest({"file:///home/index.html"}) == ResourceDecision::ALLOW);

    manager.setAdBlockEnabled(false);
    CHECK(manager.checkResourceRequest(blockedScript) == ResourceDecision::ALLOW);

    sb::SecurityManagerAdapter secondManager;
    secondManager.setAdBlockEnabled(true);
    CHECK(secondManager.checkResourceRequest(blockedDomain) == ResourceDecision::ALLOW);

    manager.setAdBlockEnabled(true);
    CHECK(manager.checkResourceRequest(blockedDomain) == ResourceDecision::BLOCK);
    const char binaryRules[] = "||new.site^\0\n";
    std::istringstream invalidRules(std::string(binaryRules, sizeof(binaryRules) - 1));
    CHECK(manager.loadAdBlockRules(invalidRules) == LoadResult::INVALID_TEXT);
    CHECK(manager.checkResourceRequest(blockedDomain) == ResourceDecision::BLOCK);

    std::istringstream replacement(
        "||cdn.test^$image\n/styles/ads$stylesheet\n/api/ads$xmlhttprequest,~third-party\n");
    CHECK(manager.loadAdBlockRules(replacement) == LoadResult::OK);
    CHECK(manager.checkResourceRequest(blockedDomain) == ResourceDecision::ALLOW);
    CHECK(manager.checkResourceRequest({"https://cdn.test/banner", ResourceType::IMAGE}) ==
          ResourceDecision::BLOCK);
    CHECK(manager.checkResourceRequest({"https://site.test/styles/ads", ResourceType::STYLESHEET}) ==
          ResourceDecision::BLOCK);
    CHECK(manager.checkResourceRequest({"https://site.test/api/ads", ResourceType::XHR, RequestParty::FIRST_PARTY}) ==
          ResourceDecision::BLOCK);
    CHECK(manager.checkResourceRequest({"https://site.test/api/ads", ResourceType::XHR, RequestParty::THIRD_PARTY}) ==
          ResourceDecision::ALLOW);
    CHECK(secondManager.checkResourceRequest({"https://cdn.test/banner", ResourceType::IMAGE}) ==
          ResourceDecision::ALLOW);
}
