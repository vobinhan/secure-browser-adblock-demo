#include "security_manager_adapter.h"

#include <cstdio>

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

    CHECK(argc == 2);
    sb::SecurityManagerAdapter manager;
    CHECK(manager.loadAdBlockRulesFromFile(argv[1]) == SB_ADBLOCK_OK);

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

    sb_adblock_rule_counts_t counts{};
    CHECK(manager.getAdBlockRuleCounts(counts) == SB_ADBLOCK_OK);
    CHECK(counts.blocked_domains == 2 && counts.url_block_rules == 1);

    sb::SecurityManagerAdapter secondManager;
    secondManager.setAdBlockEnabled(true);
    CHECK(secondManager.checkResourceRequest(blockedDomain) == ResourceDecision::ALLOW);

    manager.setAdBlockEnabled(true);
    CHECK(manager.checkResourceRequest(blockedDomain) == ResourceDecision::BLOCK);
    const char binaryRules[] = "||new.site^\0\n";
    CHECK(manager.loadAdBlockRulesFromText({binaryRules, sizeof(binaryRules) - 1}) == SB_ADBLOCK_ERROR_RULE);
    CHECK(manager.checkResourceRequest(blockedDomain) == ResourceDecision::BLOCK);

    CHECK(manager.loadAdBlockRulesFromText(
          "||cdn.test^$image\n/styles/ads$stylesheet\n/api/ads$xmlhttprequest,~third-party\n") ==
          SB_ADBLOCK_OK);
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
