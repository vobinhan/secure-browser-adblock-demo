#include <secure_browser_adblock/adblock.h>

#include <stdio.h>

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1; \
        } \
    } while (0)

static int checkDecision(const sb_adblock_t* adblock, const char* url, uint32_t options,
                         sb_adblock_decision_t expected)
{
    sb_adblock_decision_t decision = SB_ADBLOCK_ALLOW;
    CHECK(sb_adblock_evaluate_request(adblock, url, options, &decision) == SB_ADBLOCK_OK);
    if (decision != expected) {
        fprintf(stderr, "%s: expected decision %d, got %d\n", url, expected, decision);
        return 1;
    }
    return 0;
}

static int testRequestRules(sb_adblock_t* adblock)
{
    const char input[] =
        "||CDN.EXAMPLE^$image\n"
        "@@||keep.cdn.example^$image,~third-party\n"
        "/js/ads$script,image\n"
        "@@/trusted$xmlhttprequest,~third-party\n"
        "||127.0.0.1^\n"
        "||0.0.2^\n"
        "/ads*banner\n"
        "/ads[0-9]/\n"
        "||valid.example/ads.js\n"
        "||ignore.example^$domain=site.example\n";
    CHECK(sb_adblock_load_text(adblock, input, sizeof(input) - 1) == SB_ADBLOCK_OK);
    sb_adblock_rule_counts_t counts;
    CHECK(sb_adblock_get_rule_counts(adblock, &counts) == SB_ADBLOCK_OK);
    CHECK(counts.accepted_lines == 6 && counts.ignored_lines == 4);
    CHECK(checkDecision(adblock, "https://a.cdn.example/logo", SB_ADBLOCK_OPT_IMAGE, SB_ADBLOCK_BLOCK) == 0);
    CHECK(checkDecision(adblock, "https://a.cdn.example/logo", SB_ADBLOCK_OPT_SCRIPT, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://a.cdn.example.evil/logo", SB_ADBLOCK_OPT_IMAGE, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://keep.cdn.example/logo",
                        SB_ADBLOCK_OPT_IMAGE | SB_ADBLOCK_OPT_FIRST_PARTY, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://keep.cdn.example/logo",
                        SB_ADBLOCK_OPT_IMAGE | SB_ADBLOCK_OPT_THIRD_PARTY, SB_ADBLOCK_BLOCK) == 0);
    CHECK(checkDecision(adblock, "https://site.example/js/ads", SB_ADBLOCK_OPT_SCRIPT, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://site.example/js/ads",
                        SB_ADBLOCK_OPT_SCRIPT | SB_ADBLOCK_OPT_IMAGE, SB_ADBLOCK_BLOCK) == 0);
    CHECK(checkDecision(adblock, "http://127.0.0.1:8766/ordinary", 0, SB_ADBLOCK_BLOCK) == 0);
    CHECK(checkDecision(adblock, "http://127.0.0.2:8766/ordinary", 0, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "http://127.0.0.1:8766/trusted",
                        SB_ADBLOCK_OPT_XHR | SB_ADBLOCK_OPT_FIRST_PARTY, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "http://127.0.0.1:8766/trusted", SB_ADBLOCK_OPT_XHR, SB_ADBLOCK_BLOCK) == 0);

    sb_adblock_decision_t decision = SB_ADBLOCK_BLOCK;
    CHECK(sb_adblock_evaluate_request(adblock, "https://", 0, &decision) == SB_ADBLOCK_ERROR_ARGUMENT);
    CHECK(decision == SB_ADBLOCK_ALLOW);
    CHECK(sb_adblock_evaluate_request(adblock, "https://site.example:65536/", 0, &decision) == SB_ADBLOCK_ERROR_ARGUMENT);
    CHECK(sb_adblock_evaluate_request(adblock, "file:///tmp/ads.js", 0, &decision) == SB_ADBLOCK_ERROR_ARGUMENT);
    CHECK(sb_adblock_evaluate_request(adblock, "https://user@site.example/ads", 0, &decision) == SB_ADBLOCK_ERROR_ARGUMENT);
    CHECK(sb_adblock_evaluate_request(adblock, "https://site.example/", 1u << 12, &decision) == SB_ADBLOCK_ERROR_ARGUMENT);
    CHECK(sb_adblock_evaluate_request(adblock, "https://site.example/",
          SB_ADBLOCK_OPT_FIRST_PARTY | SB_ADBLOCK_OPT_THIRD_PARTY, &decision) == SB_ADBLOCK_ERROR_ARGUMENT);
    CHECK(sb_adblock_evaluate_request(adblock, "https://site.example/", 0, NULL) == SB_ADBLOCK_ERROR_ARGUMENT);
    return 0;
}

int main(int argc, char** argv)
{
    CHECK(argc == 2 || argc == 3);
    sb_adblock_t* adblock = NULL;
    sb_adblock_rule_counts_t counts = {0};
    CHECK(sb_adblock_create(NULL) == SB_ADBLOCK_ERROR_ARGUMENT);
    CHECK(sb_adblock_create(&adblock) == SB_ADBLOCK_OK);
    CHECK(sb_adblock_get_rule_counts(adblock, &counts) == SB_ADBLOCK_OK);
    CHECK(counts.accepted_lines == 0 && counts.ignored_lines == 0);
    CHECK(sb_adblock_get_rule_counts(adblock, NULL) == SB_ADBLOCK_ERROR_ARGUMENT);

    CHECK(sb_adblock_load_file(adblock, argv[1]) == SB_ADBLOCK_OK);
    CHECK(sb_adblock_get_rule_counts(adblock, &counts) == SB_ADBLOCK_OK);
    CHECK(counts.accepted_lines == 7 && counts.ignored_lines == 2);
    CHECK(counts.blocked_domains == 2 && counts.exception_domains == 1);
    CHECK(counts.url_block_rules == 1 && counts.url_exception_rules == 1);
    CHECK(counts.css_domains == 2 && counts.global_css_rules == 1);

    const uint32_t thirdPartyScript = SB_ADBLOCK_OPT_SCRIPT | SB_ADBLOCK_OPT_THIRD_PARTY;
    CHECK(checkDecision(adblock, "HTTPS://Sub.DoubleClick.NET.:8443/file", 0, SB_ADBLOCK_BLOCK) == 0);
    CHECK(checkDecision(adblock, "https://doubleclick.net.example/file", 0, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://site.example/https://doubleclick.net/file", 0, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://sub.example.com/banner/ads_popup.js",
                        thirdPartyScript, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://doubleclick.net/banner/safe_script.js",
                        SB_ADBLOCK_OPT_SCRIPT, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://doubleclick.net/banner/safe_script.js",
                        SB_ADBLOCK_OPT_IMAGE, SB_ADBLOCK_BLOCK) == 0);
    CHECK(checkDecision(adblock, "https://site.test/banner/ads_popup.js",
                        thirdPartyScript, SB_ADBLOCK_BLOCK) == 0);
    CHECK(checkDecision(adblock, "https://site.test/banner/ads_popup.js",
                        SB_ADBLOCK_OPT_SCRIPT, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://site.test/#/banner/ads_popup.js", thirdPartyScript, SB_ADBLOCK_ALLOW) == 0);
    CHECK(checkDecision(adblock, "https://vnexpress.net/article", 0, SB_ADBLOCK_ALLOW) == 0);

    const char mixed[] = "\xef\xbb\xbf" "BLOCK.example##.ad\r\n"
        "block-domain Ad.Example\r\nblock-domain ad.example.\r\n"
        "allow-domain safe.example\r\n"
        "||narrow.example^$domain=example.com\r\n"
        "example.com,~negated.example##.bad\r\n"
        "example.com#@#.exception\r\n"
        "example.com#?#.extended\r\n"
        "||^\r\n"
        "\r\n"
        "# legacy header";
    CHECK(sb_adblock_load_text(adblock, mixed, sizeof(mixed) - 1) == SB_ADBLOCK_OK);
    CHECK(sb_adblock_get_rule_counts(adblock, &counts) == SB_ADBLOCK_OK);
    CHECK(counts.accepted_lines == 4 && counts.ignored_lines == 7);
    CHECK(counts.blocked_domains == 1 && counts.exception_domains == 1 && counts.css_domains == 1);
    CHECK(counts.url_block_rules == 0 && counts.url_exception_rules == 0 && counts.global_css_rules == 0);

    char missing[4096];
    const int pathSize = snprintf(missing, sizeof(missing), "%s/missing.rules", argv[1]);
    CHECK(pathSize > 0 && (size_t)pathSize < sizeof(missing));
    CHECK(sb_adblock_load_file(adblock, missing) == SB_ADBLOCK_ERROR_IO);
    const char binary[] = "||unused.example^\nembedded\0nul\n";
    CHECK(sb_adblock_load_text(adblock, binary, sizeof(binary) - 1) == SB_ADBLOCK_ERROR_RULE);
    CHECK(sb_adblock_load_text(adblock, NULL, 1) == SB_ADBLOCK_ERROR_ARGUMENT);
    CHECK(sb_adblock_get_rule_counts(adblock, &counts) == SB_ADBLOCK_OK);
    CHECK(counts.accepted_lines == 4 && counts.css_domains == 1 && counts.blocked_domains == 1);
    CHECK(checkDecision(adblock, "http://ad.example/", 0, SB_ADBLOCK_BLOCK) == 0);

    CHECK(testRequestRules(adblock) == 0);

    if (argc == 3) {
        CHECK(sb_adblock_load_file(adblock, argv[2]) == SB_ADBLOCK_OK);
        CHECK(sb_adblock_get_rule_counts(adblock, &counts) == SB_ADBLOCK_OK);
        CHECK(counts.blocked_domains > 0 && counts.accepted_lines == counts.blocked_domains);
        CHECK(checkDecision(adblock, "https://s.eclick.vn/banner", 0, SB_ADBLOCK_BLOCK) == 0);
        CHECK(checkDecision(adblock, "https://scdn.eclick.vn/delivery/dfp/prebid.js", 0, SB_ADBLOCK_BLOCK) == 0);
        CHECK(checkDecision(adblock, "https://vnexpress.net/", 0, SB_ADBLOCK_ALLOW) == 0);
        printf("Loaded %llu saved EasyList domain rules and verified request decisions\n",
               (unsigned long long)counts.blocked_domains);
    }

    CHECK(sb_adblock_load_text(adblock, NULL, 0) == SB_ADBLOCK_OK);
    CHECK(sb_adblock_get_rule_counts(adblock, &counts) == SB_ADBLOCK_OK);
    CHECK(counts.accepted_lines == 0 && counts.ignored_lines == 0 && counts.css_domains == 0);
    CHECK(checkDecision(adblock, "http://127.0.0.1:8766/ordinary", 0, SB_ADBLOCK_ALLOW) == 0);
    sb_adblock_destroy(adblock);
    sb_adblock_destroy(NULL);
    return 0;
}
