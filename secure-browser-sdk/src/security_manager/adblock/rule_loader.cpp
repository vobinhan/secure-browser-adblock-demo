#include "rule_loader.h"

#include "rule_parser.h"

#include <atomic>
#include <fstream>
#include <string_view>
#include <utility>

namespace sb::adblock {

void AdBlockLoader::dispatchRule(RuleStorage& storage, ParsedRule rule)
{
    switch (rule.type) {
    case RuleType::BLOCK_DOMAIN:
        storage.blockedDomains.insert(std::move(rule.pattern));
        break;
    case RuleType::EXCEPTION_DOMAIN:
        storage.exceptionDomains.insert(std::move(rule.pattern));
        break;
    case RuleType::URL_PATTERN: {
        UrlRule urlRule{std::move(rule.pattern), rule.options, rule.isDomainAnchor};
        if (rule.isException) {
            storage.urlExceptionRules.push_back(std::move(urlRule));
        } else {
            storage.urlBlockRules.push_back(std::move(urlRule));
        }
        break;
    }
    case RuleType::CSS_HIDING:
        if (rule.targetDomains.empty()) {
            storage.globalCssRules.push_back(std::move(rule.pattern));
        } else {
            for (auto& domain : rule.targetDomains) {
                storage.cssHidingRules[std::move(domain)].push_back(rule.pattern);
            }
        }
        break;
    }
}

LoadResult AdBlockLoader::loadFromFile(const std::filesystem::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return LoadResult::IO_ERROR;
    }
    return loadFromStream(stream);
}

LoadResult AdBlockLoader::loadFromStream(std::istream& stream)
{
    constexpr std::string_view UTF8_BOM = "\xef\xbb\xbf";
    auto storage = std::make_shared<RuleStorage>();
    storage->blockedDomains.reserve(1024);
    storage->urlBlockRules.reserve(256);

    std::string rawLine;
    bool isFirstLine = true;
    while (std::getline(stream, rawLine)) {
        std::string_view line(rawLine);
        if (isFirstLine && line.substr(0, UTF8_BOM.size()) == UTF8_BOM) {
            line.remove_prefix(UTF8_BOM.size());
        }
        isFirstLine = false;
        if (line.find('\0') != std::string_view::npos) {
            return LoadResult::INVALID_TEXT;
        }

        auto rule = BasicRuleParser::parseLine(line);
        if (rule) {
            dispatchRule(*storage, std::move(*rule));
            ++storage->acceptedLines;
        } else {
            ++storage->ignoredLines;
        }
    }
    if (stream.bad() || !stream.eof()) {
        return LoadResult::IO_ERROR;
    }

    storage->urlBlockRules.shrink_to_fit();
    storage->urlExceptionRules.shrink_to_fit();
    storage->globalCssRules.shrink_to_fit();
    std::shared_ptr<const RuleStorage> snapshot(std::move(storage));
    std::atomic_store_explicit(&m_storage, std::move(snapshot), std::memory_order_release);
    return LoadResult::OK;
}

std::shared_ptr<const RuleStorage> AdBlockLoader::getStorage() const
{
    std::shared_ptr<const RuleStorage> snapshot = std::atomic_load(&m_storage);
    return snapshot;
}

} // namespace sb::adblock
