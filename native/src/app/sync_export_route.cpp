// Domain: service-runtime
#include "app/sync_export_route.h"

#include "app/reply.h"
#include "replica/sync_export.h"

#include <portus/text.hpp>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace tendentia::app {
namespace {

std::optional<std::int64_t> read_position(const std::string& text) {
    constexpr double kMaxSafeInteger = 9'007'199'254'740'991;
    const std::optional<double> number = portus::js_number(text);
    if (!number || *number < 0 || *number > kMaxSafeInteger || std::trunc(*number) != *number)
        return std::nullopt;
    return static_cast<std::int64_t>(*number);
}

portus::Reply reply_to(const portus::RequestContext& request, store::ConnectionPool& database,
                       const access::Gate& gate) {
    constexpr int kBadRequest = 400;
    constexpr int kForbidden = 403;
    const access::Decision decision = gate.decide(request);
    if (!decision.is_allowed) return error_reply(kForbidden, decision.reason);
    const std::optional<std::int64_t> after =
        read_position(request.query_first("after").value_or("0"));
    if (!after) return error_reply(kBadRequest, "after は 0 以上の整数で指定してください");
    return json_reply(replica::export_since(*database.borrow(), *after));
}

} // namespace

portus::RouteDef sync_export_route(store::ConnectionPool& database, const access::Gate& gate) {
    return {"GET", "/api/sync/export", [&database, &gate](portus::RequestContext& request) {
                portus::Reply reply = reply_to(request, database, gate);
                reply.headers.emplace_back("cache-control", "no-store");
                return reply;
            }};
}

} // namespace tendentia::app
