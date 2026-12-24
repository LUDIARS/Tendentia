// Domain: service-runtime
#include "login/login_config.h"

#include <portus/text.hpp>
#include <portus/web/net/web_url.hpp>

#include <algorithm>
#include <array>

namespace tendentia::login {
namespace {

bool is_secure_origin(const std::string& text, bool allows_loopback) {
    constexpr std::array<std::string_view, 3> kLoopback{"localhost", "127.0.0.1", "[::1]"};
    const auto url = portus::web::net::parse_web_url(text);
    if (!url || url->origin() != text) return false;
    return url->protocol == "https:" || (allows_loopback && url->protocol == "http:" &&
                                         std::ranges::contains(kLoopback, url->hostname));
}

} // namespace

support::Expected<std::optional<LoginConfig>> read_login_config(
    const support::EnvironmentLookup& environment) {
    const auto read = [&](const char* name) {
        return std::string(portus::ecma_trim(environment(name).value_or("")));
    };
    LoginConfig config{.cernere_url = read("CERNERE_URL"),
                       .cernere_public_url = read("TENDENTIA_CERNERE_PUBLIC_URL"),
                       .client_id = read("CERNERE_PROJECT_CLIENT_ID"),
                       .client_secret = read("CERNERE_PROJECT_CLIENT_SECRET")};
    const std::array<const std::string*, 4> values{&config.cernere_url, &config.cernere_public_url,
                                                   &config.client_id, &config.client_secret};
    const auto missing = std::ranges::count_if(values, &std::string::empty);
    if (missing == std::ssize(values)) return std::optional<LoginConfig>();
    if (missing > 0)
        return support::failure("Cernere のログインの設定は 4 つそろえて渡してください");
    if (!is_secure_origin(config.cernere_public_url, false) ||
        !is_secure_origin(config.cernere_url, true)) {
        return support::failure("Cernere の URL は https の Origin で指定してください");
    }
    return std::optional(std::move(config));
}

} // namespace tendentia::login
