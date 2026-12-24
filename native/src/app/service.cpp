// Domain: service-runtime
#include "app/service.h"

#include <utility>

namespace tendentia::app {
namespace {

// Hono の c.json と同じ見出し (charset を付けない)
portus::Reply json_reply(const portus::Json& data, int status = 200) {
    return portus::Reply(status, data.dump(), {{"content-type", "application/json"}});
}

} // namespace

portus::HttpServerOptions http_options(const ServiceConfig& config, const portus::Logger& log) {
    portus::HttpServerOptions options;
    options.log = log;
    options.routing.strict_paths = true;
    options.routing.head_uses_get = true;
    const portus::Json health =
        portus::Json::object({{"ok", true}, {"service", "tendentia"}, {"version", config.version}});
    options.routes.emplace_back("GET", "/health",
                                [health](portus::RequestContext&) { return json_reply(health); });
    return options;
}

} // namespace tendentia::app
