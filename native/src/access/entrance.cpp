// Domain: service-runtime
#include "access/entrance.h"

#include <portus/text.hpp>
#include <portus/util.hpp>
#include <portus/web/net/web_url.hpp>

#include <algorithm>
#include <utility>

namespace tendentia::access {
namespace {

constexpr std::size_t kMaxHostLength = 253;
constexpr std::size_t kMaxLabelLength = 63;

bool is_lower_alnum(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

// /^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$/
bool is_label(std::string_view label) {
    return !label.empty() && label.size() <= kMaxLabelLength && is_lower_alnum(label.front()) &&
           is_lower_alnum(label.back()) &&
           std::ranges::all_of(label, [](char c) { return is_lower_alnum(c) || c == '-'; });
}

bool is_host_name(std::string_view host) {
    return host.size() <= kMaxHostLength && std::ranges::all_of(portus::split(host, '.'), is_label);
}

support::Expected<std::vector<std::string>> parse_hosts(const std::string& text) {
    std::vector<std::string> hosts;
    for (const std::string& part : portus::split(text, ',')) {
        std::string host = portus::to_lower(portus::ecma_trim(part));
        if (host.empty()) continue;
        if (!is_host_name(std::string_view(host).substr(host.starts_with('.') ? 1 : 0)))
            return support::failure("LUDIARS_ALLOWED_HOSTS に不正なホスト名があります");
        hosts.push_back(std::move(host));
    }
    return hosts;
}

} // namespace

support::Expected<PublicEntrance> read_public_entrance(
    const support::EnvironmentLookup& environment) {
    PublicEntrance entrance;
    support::Expected<std::vector<std::string>> hosts =
        parse_hosts(environment("LUDIARS_ALLOWED_HOSTS").value_or(""));
    if (!hosts) return support::Unexpected(hosts.error());
    entrance.hosts = std::move(hosts).value();

    const std::optional<std::string> written = environment("TENDENTIA_SELF_URL");
    const std::string text = written ? std::string(portus::ecma_trim(*written)) : std::string();
    if (text.empty()) return entrance;
    const auto url = portus::web::net::parse_web_url(text);
    if (!url || url->protocol != "https:" || url->origin() != text)
        return support::failure("TENDENTIA_SELF_URL は https の Origin で指定してください");
    entrance.origin = text;
    entrance.hosts.push_back(url->host());
    return entrance;
}

bool matches_host(std::string_view host, std::span<const std::string> allowed) {
    if (host.empty() || host.find_first_of(" \t\r\n\v\f,/@\\?#%") != std::string_view::npos)
        return false;
    const auto url = portus::web::net::parse_web_url("http://" + std::string(host));
    if (!url) return false;
    const std::string authority = portus::to_lower(host);
    return std::ranges::any_of(allowed, [&](std::string_view entry) {
        if (entry.starts_with('.'))
            return url->hostname == entry.substr(1) || url->hostname.ends_with(entry);
        return authority == entry || (!entry.contains(':') && url->hostname == entry);
    });
}

} // namespace tendentia::access
