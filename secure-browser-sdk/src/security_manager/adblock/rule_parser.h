#pragma once

#include "rules.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace sb::adblock {

class BasicRuleParser {
public:
    static std::optional<ParsedRule> parseLine(std::string_view line);

private:
    static bool startsWith(std::string_view text, std::string_view prefix);
    static std::string_view trimWhitespace(std::string_view text);
    static std::optional<ParsedRule> parseCssRule(std::string_view domainList, std::string_view selector);
    static std::optional<std::uint32_t> parseOptions(std::string_view optionList);
    static std::optional<ParsedRule> parseDomainRule(std::string_view domain, bool isException);
    static std::optional<ParsedRule> parseNetworkRule(std::string_view pattern, bool isException);
};

} // namespace sb::adblock
