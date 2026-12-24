// Domain: service-runtime
#pragma once
// /api/session の経路。ログインの始まりと終わり、今だれでログインしているか
#include "access/gate.h"
#include "app/trend_api.h"
#include "login/login_service.h"

#include <portus/http.hpp>

#include <vector>

namespace tendentia::app {

// service が nullptr なら、ログインできないと答える。gate と service は、経路の表より長く生きること
[[nodiscard]] std::vector<portus::RouteDef> session_routes(const access::Gate& gate,
                                                           login::LoginService* service);

// ログインした本人の操作を、Cernere の許可を取ってから行う
[[nodiscard]] PersonalRunner personal_runner(login::LoginService& service);

} // namespace tendentia::app
