// Domain: service-runtime
#include "access/same_machine.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <portus/text.hpp>
#include <portus/util.hpp>
#include <portus/web/net/interfaces.hpp>
#include <portus/web/net/web_url.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <string_view>
#include <utility>

namespace tendentia::access {
namespace {

using portus::web::net::WebUrl;

std::string without_trailing_dot(std::string name) {
    if (name.ends_with('.')) name.pop_back();
    return name;
}

std::string machine_hostname() {
    constexpr std::size_t kHostnameBytes = 256;
    std::array<char, kHostnameBytes> name{};
#ifdef _WIN32
    // gethostname は WSAStartup の前だと失敗する。同じ名前を、いつでも引ける方で引く
    DWORD capacity = kHostnameBytes;
    if (GetComputerNameExA(ComputerNameDnsHostname, name.data(), &capacity) == 0) return {};
#else
    if (gethostname(name.data(), name.size() - 1) != 0) return {};
#endif
    return without_trailing_dot(portus::to_lower(name.data()));
}

// IPv4 を IPv6 で包んだ形と、"%eth0" のような印をはがす
std::string normalized_address(std::string_view address) {
    constexpr std::string_view kMappedPrefix = "::ffff:";
    std::string text = portus::to_lower(address);
    if (text.starts_with(kMappedPrefix)) text.erase(0, kMappedPrefix.size());
    return text.substr(0, text.find('%'));
}

bool is_loopback(std::string_view address) {
    if (address == "::1") return true;
    const std::vector<std::string> parts = portus::split(address, '.');
    constexpr std::size_t kIpv4Parts = 4;
    constexpr std::size_t kMaxDigits = 3;
    return parts.size() == kIpv4Parts && parts.front() == "127" &&
           std::ranges::all_of(parts, [](const std::string& part) {
               return !part.empty() && part.size() <= kMaxDigits &&
                      std::ranges::all_of(part, [](char c) { return c >= '0' && c <= '9'; });
           });
}

bool is_own_address(std::string_view address, const MachineNames& machine) {
    const std::string normalized = normalized_address(address);
    return is_loopback(normalized) ||
           std::ranges::contains(machine.addresses, normalized, normalized_address);
}

bool is_own_name(const std::string& name, const MachineNames& machine) {
    if (name == "localhost" || is_own_address(name, machine)) return true;
    return !machine.hostname.empty() &&
           (name == machine.hostname ||
            name == machine.hostname.substr(0, machine.hostname.find('.')));
}

// Origin が無ければ通す (画面を直接開いた、コマンドから)。あれば、開いている名前と同じ出所だけ
bool is_same_origin(const portus::Headers& headers, const WebUrl& url) {
    const std::string origin = headers.combined("origin").value_or("");
    if (origin.empty()) return true;
    const std::string forwarded = headers.get("x-forwarded-proto");
    const std::string protocol = portus::to_lower(
        portus::ecma_trim(std::string_view(forwarded).substr(0, forwarded.find(','))));
    const std::string expected =
        protocol == "http" || protocol == "https" ? protocol + "://" + url.host() : url.origin();
    const auto written = portus::web::net::parse_web_url(origin);
    return written && written->origin() == expected;
}

} // namespace

MachineNames current_machine_names() {
    MachineNames machine{.hostname = machine_hostname(), .addresses = {}};
    for (portus::web::net::Interface& found : portus::web::net::active_interfaces())
        std::ranges::move(found.addresses, std::back_inserter(machine.addresses));
    return machine;
}

bool is_same_machine(const portus::RequestContext& request, const MachineNames& machine) {
    if (!is_own_address(request.remote_addr, machine)) return false;
    const std::string host = request.headers.get("host");
    const auto url = portus::web::net::parse_web_url("http://" + host);
    if (host.empty() || !url) return false;
    return is_own_name(without_trailing_dot(url->bare_hostname()), machine) &&
           is_same_origin(request.headers, *url);
}

} // namespace tendentia::access
