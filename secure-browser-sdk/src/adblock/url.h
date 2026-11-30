#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace sb::adblock {
struct Url {
    std::string m_host;
    std::string m_key;
};

bool isIpv4(std::string_view host);
std::optional<std::string> normalizeHost(std::string_view input);
std::optional<Url> parseUrl(std::string_view url, bool isKeyRequired);
}
