#include "rule_parser.h"

#include "url.h"

#include <utility>

namespace sb::adblock {
namespace {

constexpr std::string_view WHITESPACE = " \t\r\n\f\v";

} // namespace

bool BasicRuleParser::startsWith(std::string_view text, std::string_view prefix)
{
    return text.substr(0, prefix.size()) == prefix;
}

std::string_view BasicRuleParser::trimWhitespace(std::string_view text)
{
    const auto start = text.find_first_not_of(WHITESPACE);
    if (start == std::string_view::npos) {
        return {};
    }
    return text.substr(start, text.find_last_not_of(WHITESPACE) - start + 1);
}

std::optional<ParsedRule> BasicRuleParser::parseCssRule(std::string_view domainList, std::string_view selector)
{
    selector = trimWhitespace(selector);
    if (selector.empty() || startsWith(selector, "+js(")) {
        return std::nullopt;
    }

    ParsedRule rule{RuleType::CSS_HIDING, std::string(selector), {}};
    if (domainList.empty()) {
        return rule;
    }
    for (;;) {
        const auto comma = domainList.find(',');
        auto domain = normalizeDomain(trimWhitespace(domainList.substr(0, comma)));
        if (!domain) {
            return std::nullopt;
        }
        rule.targetDomains.push_back(std::move(*domain));
        if (comma == std::string_view::npos) {
            return rule;
        }
        domainList.remove_prefix(comma + 1);
    }
}

std::optional<std::uint32_t> BasicRuleParser::parseOptions(std::string_view optionList)
{
    constexpr struct {
        std::string_view name;
        ResourceOption flag;
    } OPTIONS[] = {
        {"script", OPT_SCRIPT},
        {"image", OPT_IMAGE},
        {"stylesheet", OPT_STYLESHEET},
        {"xmlhttprequest", OPT_XHR},
        {"third-party", OPT_THIRD_PARTY},
        {"~third-party", OPT_FIRST_PARTY}
    };

    std::uint32_t flags = OPT_NONE;
    for (;;) {
        const auto comma = optionList.find(',');
        const auto token = trimWhitespace(optionList.substr(0, comma));
        std::uint32_t flag = OPT_NONE;
        for (const auto& option : OPTIONS) {
            if (option.name == token) {
                flag = option.flag;
                break;
            }
        }
        if (flag == OPT_NONE) {
            return std::nullopt;
        }
        flags |= flag;
        if (comma == std::string_view::npos) {
            break;
        }
        optionList.remove_prefix(comma + 1);
    }
    if ((flags & OPT_THIRD_PARTY) && (flags & OPT_FIRST_PARTY)) {
        return std::nullopt;
    }
    return flags;
}

std::optional<ParsedRule> BasicRuleParser::parseDomainRule(std::string_view domain, bool isException)
{
    auto normalizedDomain = normalizeDomain(domain);
    if (!normalizedDomain) {
        return std::nullopt;
    }
    auto type = RuleType::BLOCK_DOMAIN;
    if (isException) {
        type = RuleType::EXCEPTION_DOMAIN;
    }
    return ParsedRule{type, std::move(*normalizedDomain), {}, OPT_NONE, isException};
}

std::optional<ParsedRule> BasicRuleParser::parseNetworkRule(std::string_view pattern, bool isException)
{
    std::uint32_t flags = OPT_NONE;
    const auto dollar = pattern.find_last_of('$');
    if (dollar != std::string_view::npos) {
        const auto options = parseOptions(pattern.substr(dollar + 1));
        if (!options) {
            return std::nullopt;
        }
        flags = *options;
        pattern = trimWhitespace(pattern.substr(0, dollar));
    }
    if (pattern.empty() || pattern.find_first_of(WHITESPACE) != std::string_view::npos) {
        return std::nullopt;
    }
    if (startsWith(pattern, "||")) {
        auto domain = pattern.substr(2);
        if (!domain.empty() && domain.back() == '^') {
            domain.remove_suffix(1);
        }
        if (flags == OPT_NONE) {
            return parseDomainRule(domain, isException);
        }
        auto normalizedDomain = normalizeDomain(domain);
        if (!normalizedDomain) {
            return std::nullopt;
        }
        return ParsedRule{RuleType::URL_PATTERN, std::move(*normalizedDomain), {}, flags, isException, true};
    }
    const bool isRegex = pattern.size() > 1 && pattern.front() == '/' && pattern.back() == '/';
    if (isRegex || pattern.find_first_of("*^|") != std::string_view::npos) {
        return std::nullopt;
    }
    return ParsedRule{RuleType::URL_PATTERN, std::string(pattern), {}, flags, isException};
}

std::optional<ParsedRule> BasicRuleParser::parseLine(std::string_view line)
{
    line = trimWhitespace(line);
    if (line.empty() || line.front() == '!' || line.front() == '[') {
        return std::nullopt;
    }

    const auto cssSeparator = line.find("##");
    for (const auto marker : {"#@#", "#?#", "#@?#", "#$#", "#@$#", "#%#", "#@%#"}) {
        if (line.find(marker) < cssSeparator) {
            return std::nullopt;
        }
    }
    if (cssSeparator != std::string_view::npos) {
        return parseCssRule(line.substr(0, cssSeparator), line.substr(cssSeparator + 2));
    }
    if (line.front() == '#') {
        return std::nullopt;
    }
    for (const std::string_view action : {"block-domain", "allow-domain"}) {
        if (startsWith(line, action) && line.size() > action.size() &&
            WHITESPACE.find(line[action.size()]) != std::string_view::npos) {
            return parseDomainRule(trimWhitespace(line.substr(action.size())), action == "allow-domain");
        }
    }

    const bool isException = startsWith(line, "@@");
    if (isException) {
        line.remove_prefix(2);
    }
    return parseNetworkRule(line, isException);
}

} // namespace sb::adblock
