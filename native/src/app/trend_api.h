// Domain: service-runtime
#pragma once
// /api/trend-crawler/* の経路。入口の判定をしてから、保存した分と巡回を呼ぶ
#include "access/gate.h"
#include "app/view_cache.h"
#include "crawl/crawl_worker.h"
#include "store/connection_pool.h"
#include "support/expected.h"
#include "support/utc_time.h"

#include <portus/http.hpp>

#include <functional>
#include <string_view>
#include <vector>

namespace tendentia::app {

// ログインした本人の操作を、本人の確認と一緒に行う。確かめられなければ失敗。execute
// の例外はそのまま通す
using PersonalRunner = std::function<support::Expected<portus::Reply>(
    const portus::RequestContext& request, const access::SessionUser& user, std::string_view action,
    const std::function<portus::Reply()>& execute)>;

struct TrendApiOptions {
    store::ConnectionPool& database;
    const access::Gate& gate;
    crawl::CrawlWorker* crawler = nullptr; // viewer は巡回しない
    PersonalRunner run_personal;           // gate がログインを扱うなら必ず渡す
    std::function<support::UtcTime()> clock = support::current_time;
};

// Thread-safety: thread-safe。routes() の表より長く生きること
class TrendApi {
public:
    explicit TrendApi(TrendApiOptions options);

    [[nodiscard]] std::vector<portus::RouteDef> routes();

private:
    struct Call {
        portus::RequestContext& http;
        access::Decision caller;
    };
    using Method = portus::Reply (TrendApi::*)(Call&);

    [[nodiscard]] portus::Handler guarded(Method method, access::Scope scope);
    [[nodiscard]] portus::Reply personal(Call& call, std::string_view action,
                                         const std::function<portus::Reply()>& execute);
    [[nodiscard]] bool is_busy() const;

    portus::Reply get_access(Call& call);
    portus::Reply get_tendency(Call& call);
    portus::Reply get_config(Call& call);
    portus::Reply put_config(Call& call);
    portus::Reply get_overview(Call& call);
    portus::Reply get_map(Call& call);
    portus::Reply get_interest(Call& call);
    portus::Reply put_interest(Call& call);
    portus::Reply post_click(Call& call);
    portus::Reply post_refresh(Call& call);
    portus::Reply no_such_route(Call& call);

    TrendApiOptions options_;
    ViewCache views_;
};

} // namespace tendentia::app
