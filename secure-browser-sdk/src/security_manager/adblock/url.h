#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace sb::adblock {

std::optional<std::string> normalizeDomain(std::string_view domain);
std::optional<std::string> getHttpHost(std::string_view url);

} // namespace sb::adblock
