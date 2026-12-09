#include "url.h"

#include <algorithm>
#include <utility>

namespace sb::adblock {
namespace {
bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::string toLowerAscii(std::string_view value) {
    std::string result(value);
    for (char& c : result) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c + ('a' - 'A'));
        }
    }
    return result;
}
}

bool isIpv4(std::string_view host) {
    unsigned components = 0;
    while (!host.empty()) {
        const auto dot = host.find('.');
        const auto octet = host.substr(0, dot);
        if (octet.empty() || octet.size() > 3 ||
            (octet.size() > 1 && octet.front() == '0') ||
            !std::all_of(octet.begin(), octet.end(), isDigit)) {
            return false;
        }
        unsigned value = 0;
        for (char c : octet) {
            value = value * 10 + static_cast<unsigned>(c - '0');
        }
        if (value > 255) {
            return false;
        }
        ++components;
        if (dot == host.npos) {
            break;
        }
        host.remove_prefix(dot + 1);
    }
    return components == 4;
}

std::optional<std::string> normalizeHost(std::string_view input) {
    if (!input.empty() && input.back() == '.') {
        input.remove_suffix(1);
    }
    if (input.empty() || input.size() > 253 || input.back() == '.') {
        return std::nullopt;
    }

    auto host = toLowerAscii(input);
    const std::string_view name(host);
    auto remaining = name;
    for (;;) {
        const auto dot = remaining.find('.');
        const auto label = remaining.substr(0, dot);
        if (label.empty() || label.size() > 63 || label.front() == '-' ||
            label.back() == '-' || !std::all_of(label.begin(), label.end(), [](char c) {
                return isDigit(c) || (c >= 'a' && c <= 'z') || c == '-';
            })) {
            return std::nullopt;
        }
        if (dot == remaining.npos) {
            if (std::all_of(label.begin(), label.end(), isDigit) && !isIpv4(name)) {
                return std::nullopt;
            }
            if (label.size() >= 2 && label.substr(0, 2) == "0x" &&
                std::all_of(label.begin() + 2, label.end(), [](char c) {
                    return isDigit(c) || (c >= 'a' && c <= 'f');
                })) {
                return std::nullopt;
            }
            return host;
        }
        remaining.remove_prefix(dot + 1);
    }
}

std::optional<Url> parseUrl(std::string_view url, bool isKeyRequired) {
    if (std::any_of(url.begin(), url.end(), [](unsigned char c) {
            return c <= 32 || c == 127 || c == '\\';
        })) {
        return std::nullopt;
    }

    const auto schemeEnd = url.find("://");
    if (schemeEnd == url.npos) {
        return std::nullopt;
    }
    const auto scheme = toLowerAscii(url.substr(0, schemeEnd));
    if (scheme != "http" && scheme != "https") {
        return std::nullopt;
    }
    url.remove_prefix(schemeEnd + 3);
    const auto authorityEnd = url.find_first_of("/?#");
    auto authority = url.substr(0, authorityEnd);
    if (authority.find('@') != authority.npos) {
        return std::nullopt;
    }
    const auto colon = authority.find(':');
    auto host = normalizeHost(authority.substr(0, colon));
    if (!host) {
        return std::nullopt;
    }

    unsigned port;
    if (scheme == "https") {
        port = 443;
    } else {
        port = 80;
    }
    const auto defaultPort = port;
    if (colon != authority.npos) {
        const auto number = authority.substr(colon + 1);
        if (number.empty() || number.size() > 5 ||
            !std::all_of(number.begin(), number.end(), isDigit)) {
            return std::nullopt;
        }
        port = 0;
        for (char c : number) {
            port = port * 10 + static_cast<unsigned>(c - '0');
        }
        if (port > 65535) {
            return std::nullopt;
        }
    }

    Url result{std::move(*host), {}};
    if (isKeyRequired) {
        std::string_view path;
        if (authorityEnd != url.npos) {
            path = url.substr(authorityEnd);
            path = path.substr(0, path.find('#'));
        }
        result.m_key = scheme + "://" + result.m_host;
        if (port != defaultPort) {
            result.m_key += ":" + std::to_string(port);
        }
        if (path.empty() || path.front() != '/') {
            result.m_key += '/';
        }
        result.m_key += path;
    }
    return result;
}
}
