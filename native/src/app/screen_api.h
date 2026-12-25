// Domain: service-runtime
#pragma once
// 画面の経路。/screen/* は、画面に差し込む HTML の部品を返す
//   見せてよい範囲は /api/* と同じ判定で決める
#include "access/gate.h"
#include "analysis/outlook.h"
#include "app/personal.h"
#include "app/view_cache.h"
#include "login/login_service.h"
#include "research/research_worker.h"
#include "store/connection_pool.h"
#include "support/utc_time.h"
#include "x_sample/x_worker.h"

#include <portus/http.hpp>

#include <functional>
#include <memory>
#include <vector>

namespace tendentia::app {

struct ScreenApiOptions {
    store::ConnectionPool& database;
    const access::Gate& gate;
    ViewCache& views;
    login::LoginService* login = nullptr; // 無ければ、ログインのボタンを出さない
    PersonalRunner run_personal;          // gate がログインを扱うなら必ず渡す
    std::function<bool()> is_busy;        // 巡回しているか。無ければ、していない扱い
    // 解析の見通し。解析を動かしていない所 (viewer) では渡さない
    std::function<std::shared_ptr<const analysis::Outlook>()> latest_outlook = nullptr;
    const research::ResearchBoard* research = nullptr; // 解析と同じく、viewer では渡さない
    const x_sample::XBoard* x = nullptr;               // 同じ
    std::function<support::UtcTime()> clock = support::current_time;
};

// Thread-safety: thread-safe。routes() の表より長く生きること
class ScreenApi {
public:
    explicit ScreenApi(ScreenApiOptions options);

    [[nodiscard]] std::vector<portus::RouteDef> routes();

private:
    struct Call {
        portus::RequestContext& http;
        access::Decision caller;
    };
    using Method = portus::Reply (ScreenApi::*)(Call&);

    [[nodiscard]] portus::Handler guarded(Method method);

    portus::Reply get_account(Call& call);
    portus::Reply get_tendency(Call& call);
    portus::Reply get_map(Call& call);
    portus::Reply get_list(Call& call);
    portus::Reply get_outlook(Call& call);
    portus::Reply put_research(Call& call);
    portus::Reply put_x(Call& call);
    portus::Reply get_settings(Call& call);
    portus::Reply get_new_source(Call& call);
    portus::Reply put_settings(Call& call);
    portus::Reply no_such_screen(Call& call);

    ScreenApiOptions options_;
};

} // namespace tendentia::app
