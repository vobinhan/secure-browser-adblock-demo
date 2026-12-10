#pragma once

#include "rules.h"

#include <filesystem>
#include <iosfwd>
#include <memory>

namespace sb::adblock {

enum class LoadResult {
    OK,
    IO_ERROR,
    INVALID_TEXT
};

class AdBlockLoader {
public:
    LoadResult loadFromFile(const std::filesystem::path& path);
    LoadResult loadFromStream(std::istream& stream);
    std::shared_ptr<const RuleStorage> getStorage() const;

private:
    static void dispatchRule(RuleStorage& storage, ParsedRule rule);

    std::shared_ptr<const RuleStorage> m_storage = std::make_shared<const RuleStorage>();
};

} // namespace sb::adblock
