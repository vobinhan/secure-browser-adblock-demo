#include "secure_browser/adblock.h"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace {
bool digit(char c) { return c >= '0' && c <= '9'; }

std::string lower(std::string_view value) {
    std::string result(value);
    for (char& c : result) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c + ('a' - 'A'));
        }
    }
    return result;
}

bool ipv4(std::string_view host) {
    unsigned components = 0;
    while (!host.empty()) {
        const auto dot = host.find('.');
        const auto octet = host.substr(0, dot);
        if (octet.empty() || octet.size() > 3 ||
            (octet.size() > 1 && octet.front() == '0') ||
            !std::all_of(octet.begin(), octet.end(), digit)) {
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

std::optional<std::string> normalize_host(std::string_view input) {
    if (!input.empty() && input.back() == '.') {
        input.remove_suffix(1);
    }
    if (input.empty() || input.size() > 253 || input.back() == '.') {
        return std::nullopt;
    }

    auto host = lower(input);
    const std::string_view name(host);
    auto remaining = name;
    for (;;) {
        const auto dot = remaining.find('.');
        const auto label = remaining.substr(0, dot);
        if (label.empty() || label.size() > 63 || label.front() == '-' ||
            label.back() == '-' || !std::all_of(label.begin(), label.end(), [](char c) {
                return digit(c) || (c >= 'a' && c <= 'z') || c == '-';
            })) {
            return std::nullopt;
        }
        if (dot == remaining.npos) {
            if (std::all_of(label.begin(), label.end(), digit) && !ipv4(name)) {
                return std::nullopt;
            }
            if (label.size() >= 2 && label.substr(0, 2) == "0x" &&
                std::all_of(label.begin() + 2, label.end(), [](char c) {
                    return digit(c) || (c >= 'a' && c <= 'f');
                })) {
                return std::nullopt;
            }
            return host;
        }
        remaining.remove_prefix(dot + 1);
    }
}

struct Url {
    std::string host;
    std::string key;
};

std::optional<Url> parse_url(std::string_view url, bool exact) {
    if (std::any_of(url.begin(), url.end(), [](unsigned char c) {
            return c <= 32 || c == 127 || c == '\\';
        })) {
        return std::nullopt;
    }

    const auto scheme_end = url.find("://");
    if (scheme_end == url.npos) {
        return std::nullopt;
    }
    const auto scheme = lower(url.substr(0, scheme_end));
    if (scheme != "http" && scheme != "https") {
        return std::nullopt;
    }
    url.remove_prefix(scheme_end + 3);
    const auto authority_end = url.find_first_of("/?#");
    auto authority = url.substr(0, authority_end);
    if (authority.find('@') != authority.npos) {
        return std::nullopt;
    }
    const auto colon = authority.find(':');
    auto host = normalize_host(authority.substr(0, colon));
    if (!host) {
        return std::nullopt;
    }

    unsigned port = scheme == "https" ? 443 : 80;
    const auto default_port = port;
    if (colon != authority.npos) {
        const auto number = authority.substr(colon + 1);
        if (number.empty() || number.size() > 5 ||
            !std::all_of(number.begin(), number.end(), digit)) {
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
    if (exact) {
        auto path = authority_end == url.npos ? std::string_view{} : url.substr(authority_end);
        path = path.substr(0, path.find('#'));
        result.key = scheme + "://" + result.host;
        if (port != default_port) {
            result.key += ":" + std::to_string(port);
        }
        if (path.empty() || path.front() != '/') {
            result.key += '/';
        }
        result.key += path;
    }
    return result;
}

using Keys = std::unordered_set<std::string>;

bool matches_domain(const Keys& rules, const std::string& host) {
    if (rules.count(host) != 0) {
        return true;
    }
    if (!ipv4(host)) {
        for (auto dot = host.find('.'); dot != host.npos; dot = host.find('.', dot + 1)) {
            auto suffix = host.substr(dot + 1);
            if (!ipv4(suffix) && rules.count(suffix) != 0) {
                return true;
            }
        }
    }
    return false;
}

struct RuleStore {
    Keys blocked_domains;
    Keys allowed_domains;
    Keys allowed_urls;
};

std::string_view trim(std::string_view line) {
    const auto start = line.find_first_not_of(" \t\r");
    if (start == line.npos) {
        return {};
    }
    return line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
}

bool add_rule(RuleStore& rules, std::string_view line) {
    line = trim(line);
    if (line.empty() || line.front() == '#') {
        return true;
    }
    const auto split = line.find_first_of(" \t");
    const auto action = line.substr(0, split);
    if (split == line.npos) {
        return false;
    }
    const auto value = trim(line.substr(split));
    if (action == "allow-url") {
        auto url = value.find('#') == value.npos ? parse_url(value, true) : std::nullopt;
        if (!url) {
            return false;
        }
        rules.allowed_urls.insert(std::move(url->key));
        return true;
    }
    auto host = normalize_host(value);
    if (!host || (action != "block-domain" && action != "allow-domain")) {
        return false;
    }
    auto& domains = action == "block-domain" ? rules.blocked_domains : rules.allowed_domains;
    domains.insert(std::move(*host));
    return true;
}

sb_decision_t evaluate(const RuleStore& rules, const sb_request_t& request) {
    const auto url = parse_url(request.url, !rules.allowed_urls.empty());
    if (!url || rules.allowed_urls.count(url->key) != 0 ||
        matches_domain(rules.allowed_domains, url->host)) {
        return SB_DECISION_ALLOW;
    }
    return matches_domain(rules.blocked_domains, url->host) ? SB_DECISION_BLOCK : SB_DECISION_ALLOW;
}
}

struct sb_sdk {
    std::shared_ptr<const RuleStore> rules = std::make_shared<RuleStore>();
    std::atomic<bool> enabled{true};
    std::atomic<uint64_t> blocked{0};
    std::atomic<uint64_t> allowed{0};
};

sb_status_t sb_sdk_create(const sb_sdk_config_t* config, sb_sdk_t** sdk) {
    if (!sdk) {
        return SB_ERROR_ARGUMENT;
    }
    *sdk = nullptr;
    try {
        auto instance = std::make_unique<sb_sdk>();
        if (config) {
            instance->enabled = config->enable_adblock != 0;
        }
        *sdk = instance.release();
        return SB_OK;
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

void sb_sdk_destroy(sb_sdk_t* sdk) { delete sdk; }
const char* sb_sdk_version(void) { return "1.0.0"; }

sb_status_t sb_adblock_load_rules(sb_sdk_t* sdk, const char* path, uint64_t* line_error) {
    if (line_error) {
        *line_error = 0;
    }
    if (!sdk || !path || !*path) {
        return SB_ERROR_ARGUMENT;
    }
    try {
        std::ifstream file(path);
        if (!file) {
            return SB_ERROR_IO;
        }
        auto next = std::make_shared<RuleStore>();
        std::string text;
        uint64_t number = 0;
        while (std::getline(file, text)) {
            ++number;
            if (number == 1 && text.compare(0, 3, "\xEF\xBB\xBF") == 0) {
                text.erase(0, 3);
            }
            if (!add_rule(*next, text)) {
                if (line_error) {
                    *line_error = number;
                }
                return SB_ERROR_RULE;
            }
        }
        if (file.bad() || !file.eof()) {
            return SB_ERROR_IO;
        }
        std::atomic_store(&sdk->rules, std::shared_ptr<const RuleStore>(std::move(next)));
        return SB_OK;
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_adblock_check_request(sb_sdk_t* sdk, const sb_request_t* request, sb_decision_t* decision) {
    if (!decision) {
        return SB_ERROR_ARGUMENT;
    }
    *decision = SB_DECISION_ALLOW;
    if (!sdk || !request || !request->url || !*request->url) {
        return SB_ERROR_ARGUMENT;
    }
    try {
        if (sdk->enabled.load()) {
            auto rules = std::atomic_load(&sdk->rules);
            *decision = evaluate(*rules, *request);
        }
        auto& counter = *decision == SB_DECISION_BLOCK ? sdk->blocked : sdk->allowed;
        counter.fetch_add(1, std::memory_order_relaxed);
        return SB_OK;
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

sb_status_t sb_adblock_set_enabled(sb_sdk_t* sdk, int enabled) {
    if (!sdk) {
        return SB_ERROR_ARGUMENT;
    }
    sdk->enabled.store(enabled != 0);
    return SB_OK;
}

sb_status_t sb_adblock_get_stats(sb_sdk_t* sdk, sb_adblock_stats_t* stats) {
    if (!sdk || !stats) {
        return SB_ERROR_ARGUMENT;
    }
    stats->blocked = sdk->blocked.load(std::memory_order_relaxed);
    stats->allowed = sdk->allowed.load(std::memory_order_relaxed);
    return SB_OK;
}
