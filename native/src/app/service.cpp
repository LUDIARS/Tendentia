// Domain: service-runtime
#include "app/service.h"

#include "app/pages.h"
#include "app/reply.h"

#include <utility>

namespace tendentia::app {
namespace {

using portus::Json;
using portus::Reply;

// 頼まれた巡回が 1 本を長く使い、Cloudflare Access の鍵の取得が何本かを数秒使うことがある
constexpr std::size_t kWorkerThreads = 8;
constexpr int kForbidden = 403;
constexpr int kNotFound = 404;
constexpr int kInternalError = 500;

} // namespace

portus::HttpServerOptions http_options(ServiceOptions options, const portus::Logger& log) {
    portus::HttpServerOptions http;
    http.log = log;
    http.worker_threads = kWorkerThreads;
    http.routing.strict_paths = true;
    http.routing.head_uses_get = true;
    http.not_found = [](const portus::RequestHead&) {
        return text_reply(kNotFound, "404 Not Found");
    };
    http.internal_error = [](const portus::RequestHead&) {
        return text_reply(kInternalError, "Internal Server Error");
    };

    const Json health =
        Json::object({{"ok", true}, {"service", "tendentia"}, {"version", options.version}});
    http.routes.emplace_back("GET", "/health",
                             [health](portus::RequestContext&) { return json_reply(health); });
    for (portus::RouteDef& route : options.api_routes) http.routes.push_back(std::move(route));
    http.routes.emplace_back(
        "GET", "/{rest:*}",
        [&gate = options.gate, web_dir = options.web_dir](portus::RequestContext& request) {
            const access::Decision decision = gate.decide(request);
            return decision.is_allowed ? page_reply(web_dir, request.path, decision.can_edit)
                                       : text_reply(kForbidden, decision.reason);
        });
    return http;
}

} // namespace tendentia::app
