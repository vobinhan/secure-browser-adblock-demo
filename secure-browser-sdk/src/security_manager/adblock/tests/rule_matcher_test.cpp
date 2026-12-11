#include "rule_loader.h"
#include "rule_matcher.h"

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
    using namespace sb::adblock;

    CHECK(argc == 2 || argc == 3);
    AdBlockLoader loader;
    CHECK(loader.loadFromFile(argv[1]) == LoadResult::OK);
    const auto original = loader.getStorage();
    const AdBlockMatcher matcher(*original);
    const auto thirdPartyScript = OPT_SCRIPT | OPT_THIRD_PARTY;
    CHECK(matcher.shouldBlock("HTTPS://Sub.DoubleClick.NET.:8443/file", OPT_NONE));
    CHECK(!matcher.shouldBlock("https://doubleclick.net.example/file", OPT_NONE));
    CHECK(!matcher.shouldBlock("https://site.example/https://doubleclick.net/file", OPT_NONE));
    CHECK(!matcher.shouldBlock("https://sub.example.com/banner/ads_popup.js", thirdPartyScript));
    CHECK(!matcher.shouldBlock("https://doubleclick.net/banner/safe_script.js", OPT_SCRIPT));
    CHECK(matcher.shouldBlock("https://doubleclick.net/banner/safe_script.js", OPT_IMAGE));
    CHECK(matcher.shouldBlock("https://site.test/banner/ads_popup.js", thirdPartyScript));
    CHECK(!matcher.shouldBlock("https://site.test/banner/ads_popup.js", OPT_SCRIPT));
    CHECK(!matcher.shouldBlock("https://site.test/#/banner/ads_popup.js", thirdPartyScript));
    CHECK(!matcher.shouldBlock("https://vnexpress.net/", OPT_NONE));

    std::istringstream rules(
        "||cdn.example^$image\n"
        "@@||keep.cdn.example^$image,~third-party\n"
        "/js/ads$script,image\n"
        "@@/trusted$xmlhttprequest,~third-party\n"
        "||127.0.0.1^\n"
        "||0.0.2^\n"
        "/ads*banner\n"
        "/ads[0-9]/\n"
        "||valid.example/ads.js\n"
        "||ignore.example^$domain=site.example\n");
    CHECK(loader.loadFromStream(rules) == LoadResult::OK);
    const auto snapshot = loader.getStorage();
    CHECK(snapshot->acceptedLines == 6 && snapshot->ignoredLines == 4);
    const AdBlockMatcher restrictedMatcher(*snapshot);
    CHECK(restrictedMatcher.shouldBlock("https://a.cdn.example/logo", OPT_IMAGE));
    CHECK(!restrictedMatcher.shouldBlock("https://a.cdn.example/logo", OPT_SCRIPT));
    CHECK(!restrictedMatcher.shouldBlock("https://a.cdn.example.evil/logo", OPT_IMAGE));
    CHECK(!restrictedMatcher.shouldBlock("https://keep.cdn.example/logo", OPT_IMAGE | OPT_FIRST_PARTY));
    CHECK(restrictedMatcher.shouldBlock("https://keep.cdn.example/logo", OPT_IMAGE | OPT_THIRD_PARTY));
    CHECK(!restrictedMatcher.shouldBlock("https://site.example/js/ads", OPT_SCRIPT));
    CHECK(restrictedMatcher.shouldBlock("https://site.example/js/ads", OPT_SCRIPT | OPT_IMAGE));
    CHECK(restrictedMatcher.shouldBlock("http://127.0.0.1:8766/ordinary", OPT_NONE));
    CHECK(!restrictedMatcher.shouldBlock("http://127.0.0.2:8766/ordinary", OPT_NONE));
    CHECK(!restrictedMatcher.shouldBlock("http://127.0.0.1:8766/trusted", OPT_XHR | OPT_FIRST_PARTY));
    CHECK(restrictedMatcher.shouldBlock("http://127.0.0.1:8766/trusted", OPT_XHR));
    CHECK(!restrictedMatcher.shouldBlock("https://", OPT_NONE));
    CHECK(!restrictedMatcher.shouldBlock("https://127.0.0.1:65536/", OPT_NONE));
    CHECK(!restrictedMatcher.shouldBlock("https://user@127.0.0.1/ads", OPT_NONE));
    CHECK(!restrictedMatcher.shouldBlock("file:///tmp/ads.js", OPT_NONE));

    if (argc == 3) {
        CHECK(loader.loadFromFile(argv[2]) == LoadResult::OK);
        const auto easyList = loader.getStorage();
        CHECK(easyList->acceptedLines == easyList->blockedDomains.size());
        const AdBlockMatcher easyListMatcher(*easyList);
        CHECK(easyListMatcher.shouldBlock("https://s.eclick.vn/banner", OPT_NONE));
        CHECK(easyListMatcher.shouldBlock("https://scdn.eclick.vn/delivery/dfp/prebid.js", OPT_NONE));
        CHECK(!easyListMatcher.shouldBlock("https://vnexpress.net/", OPT_NONE));
    }
}
