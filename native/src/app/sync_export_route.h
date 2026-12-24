// Domain: service-runtime
#pragma once
// collector だけが出す、写しの書き出し口 (GET /api/sync/export?after=<取得の id>)
#include "access/gate.h"
#include "store/connection_pool.h"

#include <portus/http.hpp>

namespace tendentia::app {

// database と gate は、経路の表より長く生きること
[[nodiscard]] portus::RouteDef sync_export_route(store::ConnectionPool& database,
                                                 const access::Gate& gate);

} // namespace tendentia::app
