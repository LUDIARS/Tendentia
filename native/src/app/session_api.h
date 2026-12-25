// Domain: service-runtime
#pragma once
// /api/session の経路。ログインの始まりと終わり、今だれでログインしているか
#include "access/gate.h"
#include "app/personal.h"
#include "login/login_service.h"

#include <portus/http.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace tendentia::app {

enum class SessionStatus : std::uint8_t {
    Anonymous,
    Active,
    Expired,     // cookie はあるが、もう使えない
    Unconfirmed, // Cernere に確かめられない
};
struct SessionState {
    SessionStatus status = SessionStatus::Anonymous;
    std::optional<access::SessionUser> user; // Active のときだけ
};
// 今だれでログインしているか。Cernere にも確かめる
[[nodiscard]] SessionState current_session(const portus::RequestContext& request,
                                           login::LoginService* service);

// service が nullptr なら、ログインできないと答える。gate と service は、経路の表より長く生きること
[[nodiscard]] std::vector<portus::RouteDef> session_routes(const access::Gate& gate,
                                                           login::LoginService* service);

// ログインした本人の操作を、Cernere の許可を取ってから行う
[[nodiscard]] PersonalRunner personal_runner(login::LoginService& service);

} // namespace tendentia::app
