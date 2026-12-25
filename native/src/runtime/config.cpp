// Domain: service-runtime
#include "runtime/config.h"

#include "support/path_text.h"

#include <portus/text.hpp>
#include <portus/url.hpp>

#include <cmath>
#include <utility>

namespace tendentia::runtime {
namespace {

constexpr double kMaxPort = 65'535;

std::string trimmed(const std::optional<std::string>& value) {
    return value ? std::string(portus::ecma_trim(*value)) : std::string();
}

support::Expected<std::string> read_upstream(const std::string& text) {
    portus::Url url;
    if (!portus::parse_url(text, url)) {
        return support::failure(
            "viewer には TENDENTIA_UPSTREAM_URL (本社の Tendentia の https URL) が必要です");
    }
    if (url.scheme != "https")
        return support::failure("TENDENTIA_UPSTREAM_URL は https で指定してください");
    return url.origin();
}

} // namespace

std::string_view role_name(Role role) { return role == Role::Viewer ? "viewer" : "collector"; }

std::filesystem::path read_data_dir(const support::EnvironmentLookup& environment,
                                    const std::filesystem::path& root_dir) {
    std::string data_dir = trimmed(environment("TENDENTIA_DATA_DIR"));
    if (data_dir.empty()) data_dir = "data";
    return (root_dir / support::path_from_utf8(data_dir)).lexically_normal();
}

support::Expected<RuntimeConfig> read_runtime_config(const support::EnvironmentLookup& environment,
                                                     const std::filesystem::path& root_dir) {
    RuntimeConfig config;
    const std::optional<std::string> port_text = environment("TENDENTIA_PORT");
    const std::optional<double> port = port_text ? portus::js_number(*port_text) : std::nullopt;
    if (!port || *port < 1 || *port > kMaxPort || std::floor(*port) != *port) {
        return support::failure("TENDENTIA_PORT が未設定か不正です (Excubitor catalog から渡す)");
    }
    config.port = static_cast<int>(*port);

    if (std::string host = trimmed(environment("TENDENTIA_HOST")); !host.empty())
        config.host = std::move(host);

    config.data_dir = read_data_dir(environment, root_dir);
    config.web_dir = root_dir / "dist" / "web";

    const std::string role = trimmed(environment("TENDENTIA_ROLE"));
    if (role == "viewer") {
        config.role = Role::Viewer;
        support::Expected<std::string> upstream =
            read_upstream(trimmed(environment("TENDENTIA_UPSTREAM_URL")));
        if (!upstream) return support::Unexpected(upstream.error());
        config.upstream_url = std::move(upstream).value();
    } else if (!role.empty() && role != "collector") {
        return support::failure("TENDENTIA_ROLE は collector か viewer で指定してください");
    }
    return config;
}

} // namespace tendentia::runtime
