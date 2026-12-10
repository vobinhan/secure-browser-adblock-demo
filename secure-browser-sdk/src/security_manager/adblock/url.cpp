#include "url.h"

#include <algorithm>

namespace sb::adblock {
namespace {

char toLowerAscii(char ch)
{
    if (ch >= 'A' && ch <= 'Z') {
        return static_cast<char>(ch - 'A' + 'a');
    }
    return ch;
}

bool isValidPort(std::string_view port)
{
    if (port.empty() || port.size() > 5) {
        return false;
    }
    unsigned value = 0;
    for (const char ch : port) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        value = value * 10 + static_cast<unsigned>(ch - '0');
    }
    return value <= 65535;
}

} // namespace

std::optional<std::string> normalizeDomain(std::string_view domain)
{
    if (!domain.empty() && domain.back() == '.') {
        domain.remove_suffix(1);
    }
    if (domain.empty() || domain.size() > 253 || domain.back() == '.') {
        return std::nullopt;
    }

    std::string normalized;
    normalized.reserve(domain.size());
    for (std::size_t start = 0; start < domain.size();) {
        const auto end = domain.find('.', start);
        const auto label = domain.substr(start, end - start);
        if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-') {
            return std::nullopt;
        }
        for (char ch : label) {
            ch = toLowerAscii(ch);
            if (!(ch >= 'a' && ch <= 'z') && !(ch >= '0' && ch <= '9') && ch != '-') {
                return std::nullopt;
            }
            normalized.push_back(ch);
        }
        if (end == std::string_view::npos) {
            break;
        }
        normalized.push_back('.');
        start = end + 1;
    }
    return normalized;
}

std::optional<std::string> getHttpHost(std::string_view url)
{
    const auto schemeEnd = url.find("://");
    if (schemeEnd != 4 && schemeEnd != 5) {
        return std::nullopt;
    }
    std::string scheme(url.substr(0, schemeEnd));
    std::transform(scheme.begin(), scheme.end(), scheme.begin(), toLowerAscii);
    if (scheme != "http" && scheme != "https") {
        return std::nullopt;
    }
    if (std::any_of(url.begin(), url.end(), [](unsigned char ch) {
            return ch <= ' ' || ch == 127 || ch == '\\';
        })) {
        return std::nullopt;
    }
    url.remove_prefix(schemeEnd + 3);
    const auto authority = url.substr(0, url.find_first_of("/?#"));
    const auto portStart = authority.find(':');
    if (portStart != std::string_view::npos && !isValidPort(authority.substr(portStart + 1))) {
        return std::nullopt;
    }
    return normalizeDomain(authority.substr(0, portStart));
}

} // namespace sb::adblock
