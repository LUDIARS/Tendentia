// Domain: service-runtime
#include "access/gate.h"
#include "app/service.h"
#include "app/session_api.h"
#include "app/sync_export_route.h"
#include "app/trend_api.h"
#include "app/view_cache.h"
#include "crawl/crawl_worker.h"
#include "store/connection_pool.h"
#include "testing.h"
#include "trend/crawler_config.h"
#include "trend_source/ranking.h"
#include "trend_store/settings.h"

#include <portus/event_loop.hpp>
#include <portus/json.hpp>
#include <portus/net.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <functional>
#include <future>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace tendentia;
using portus::Json;

trend::Source feed(const std::string& id) {
    return {.id = id, .name = id, .url = "https://" + id + ".example.com/", .is_enabled = true};
}

access::GateOptions local_gate() {
    access::GateOptions options;
    options.machine_names = [] { return access::MachineNames(); };
    return options;
}

using Fetch = std::function<support::Expected<trend_source::Ranking>(const trend::Source&)>;

// 空いているポートで、本物の HTTP の口と巡回のスレッドを動かす
class RunningService {
public:
    explicit RunningService(access::GateOptions gate = local_gate(), Fetch fetch = {},
                            app::PersonalRunner run_personal = {})
        : pool_(folder_.path() / "data"), gate_(std::move(gate)) {
        trend::CrawlerConfig config = trend::default_crawler_config();
        config.sources = {feed("one"), feed("two")};
        trend_store::save_crawler_config(*pool_.borrow(), config);
        if (fetch) start_crawler(std::move(fetch));
        trend_.emplace(app::TrendApiOptions{.database = pool_,
                                            .gate = gate_,
                                            .crawler = crawler_ ? &*crawler_ : nullptr,
                                            .run_personal = std::move(run_personal)});
        std::vector<portus::RouteDef> routes = trend_->routes();
        routes.push_back(app::sync_export_route(pool_, gate_));
        std::ranges::move(app::session_routes(gate_, nullptr), std::back_inserter(routes));
        const portus::HttpServerOptions options =
            app::http_options({.version = "9.8.7",
                               .web_dir = folder_.path() / "web",
                               .gate = gate_,
                               .api_routes = std::move(routes)},
                              portus::Logger());
        router_.emplace(options.routes, options.routing);
        http_.emplace(loop_.loop(), options);
        loop_.loop().dispatch_sync([&] { port_ = http_->listen(0); });
    }
    ~RunningService() { http_->close(); }
    RunningService(const RunningService&) = delete;
    RunningService& operator=(const RunningService&) = delete;

    [[nodiscard]] portus::FetchResponse send(
        const std::string& method, const std::string& path, const std::string& body = {},
        std::map<std::string, std::string> headers = {}) const {
        portus::FetchRequest request;
        request.method = method;
        request.body = body;
        for (auto& [name, value] : headers) request.headers.emplace_back(name, value);
        return portus::fetch("http://127.0.0.1:" + std::to_string(port_) + path, request);
    }
    // portus::fetch は Host を選べないので、別の名前で来た要求は経路の表へ直に渡す
    [[nodiscard]] portus::Reply send_to(const std::string& host, const std::string& method,
                                        const std::string& path, const std::string& body = {},
                                        const std::map<std::string, std::string>& headers = {}) {
        const std::optional<portus::RouteMatch> match = router_->match(method, path);
        portus::RequestContext request;
        request.method = method;
        request.path = path;
        request.target = path;
        request.remote_addr = "127.0.0.1";
        request.body = body;
        request.headers.add("host", host);
        for (const auto& [name, value] : headers) request.headers.add(name, value);
        return match->def->handler(request);
    }
    [[nodiscard]] Json get(const std::string& path) const {
        const portus::FetchResponse response = send("GET", path);
        TENDENTIA_CHECK(response.status == 200);
        return Json::parse(response.body);
    }
    [[nodiscard]] const std::filesystem::path& folder() const { return folder_.path(); }

private:
    void start_crawler(Fetch fetch) {
        crawl::WorkerOptions options;
        options.data_dir = folder_.path() / "data";
        options.host_gap = std::chrono::milliseconds(0);
        options.is_scheduled = false;
        options.make_fetcher = [fetch = std::move(fetch)](const auto& /*cancel*/) {
            return [fetch](const trend::Source& source, std::size_t /*limit*/,
                           support::UtcTime /*now*/) { return fetch(source); };
        };
        crawler_.emplace(std::move(options));
    }

    testing::TempFolder folder_;
    store::ConnectionPool pool_;
    access::Gate gate_;
    std::optional<crawl::CrawlWorker> crawler_;
    std::optional<app::TrendApi> trend_;
    portus::LoopThread loop_;
    std::optional<portus::Router> router_;
    std::optional<portus::HttpServer> http_;
    int port_ = 0;
};

support::Expected<trend_source::Ranking> two_topics(const trend::Source& source) {
    trend_source::Ranking ranking;
    for (const std::string& title : {std::string("共通の話題"), source.id + "だけの話題"})
        ranking.push_back({.rank = std::ssize(ranking) + 1,
                           .title = title,
                           .subtitle = std::nullopt,
                           .url = std::nullopt,
                           .metric = std::nullopt});
    return ranking;
}

} // namespace

TENDENTIA_TEST("/health は、Node 版と同じ本文と見出しを返す") {
    const RunningService service;
    const portus::FetchResponse response = service.send("GET", "/health");
    TENDENTIA_CHECK(response.status == 200);
    TENDENTIA_CHECK_TEXT(response.body, R"({"ok":true,"service":"tendentia","version":"9.8.7"})");
    TENDENTIA_CHECK_TEXT(response.headers.get("content-type"), "application/json");
}

TENDENTIA_TEST(
    "画面: 決まったファイルだけを返し、ほかのパスは index.html、API の知らないパスは 404") {
    const RunningService service;
    TENDENTIA_CHECK(service.send("GET", "/").status == 503);
    std::filesystem::create_directory(service.folder() / "web");
    std::ofstream(service.folder() / "web" / "index.html") << "<!doctype html>";
    std::ofstream(service.folder() / "web" / "secret.txt") << "secret";
    for (const char* path : {"/", "/index.html", "/secret.txt", "/../data/tendentia.db", "/a/b/"}) {
        const portus::FetchResponse page = service.send("GET", path);
        TENDENTIA_CHECK_TEXT(page.body, "<!doctype html>");
        TENDENTIA_CHECK_TEXT(page.headers.get("content-type"), "text/html; charset=utf-8");
        TENDENTIA_CHECK_TEXT(page.headers.get("cache-control"), "no-cache");
    }
    TENDENTIA_CHECK(service.send("GET", "/app.js").status == 503);
    TENDENTIA_CHECK_TEXT(service.send("GET", "/api/nope").body, R"({"error":"not found"})");
    TENDENTIA_CHECK_TEXT(service.send("POST", "/api/trend-crawler/nope").body, "404 Not Found");
}

TENDENTIA_TEST("この端末の名前でない要求は、画面も API も断る") {
    RunningService service;
    TENDENTIA_CHECK(service.send_to("rebind.example", "GET", "/").status == 403);
    const portus::Reply refused =
        service.send_to("rebind.example", "GET", "/api/trend-crawler/overview");
    TENDENTIA_CHECK(refused.status == 403);
    TENDENTIA_CHECK_TEXT(refused.body, R"({"error":"この端末か公開 URL からだけ開けます"})");
    TENDENTIA_CHECK(service.send_to("rebind.example", "GET", "/health").status == 200);
}

TENDENTIA_TEST("設定と好み: 正しい形だけを保存し、次の読み取りに出る") {
    const RunningService service;
    Json config = service.get("/api/trend-crawler/config");
    config.set("intervalHours", 6);
    TENDENTIA_CHECK(service.send("PUT", "/api/trend-crawler/config", config.dump()).status == 200);
    TENDENTIA_CHECK(service.get("/api/trend-crawler/config") == config);
    const portus::FetchResponse broken = service.send("PUT", "/api/trend-crawler/config", "{");
    TENDENTIA_CHECK(broken.status == 400);
    TENDENTIA_CHECK(Json::parse(broken.body).at("issues").items().size() == 1);

    const std::string prefs = R"({"genreWeights":{"game":3},"keywords":["猫"]})";
    TENDENTIA_CHECK_TEXT(service.send("PUT", "/api/trend-crawler/interest", prefs).body, prefs);
    TENDENTIA_CHECK_TEXT(service.get("/api/trend-crawler/interest").dump(), prefs);
    TENDENTIA_CHECK_TEXT(service.get("/api/trend-crawler/map").at("map").at("prefs").dump(), prefs);
    TENDENTIA_CHECK(service.send("PUT", "/api/trend-crawler/interest", "[]").status == 400);
    TENDENTIA_CHECK(service.send("POST", "/api/trend-crawler/click", "{}").status == 400);
}

TENDENTIA_TEST("巡回を頼むと、終わってから結果と新しい一覧を返す。動いている間は 409") {
    std::promise<void> release;
    const std::shared_future<void> released = release.get_future().share();
    std::atomic<bool> is_held = false;
    const RunningService service(local_gate(), [&](const trend::Source& source) {
        if (is_held) released.wait();
        return two_topics(source);
    });
    TENDENTIA_CHECK(service.get("/api/trend-crawler/map").at("map").at("tiles").items().empty());
    const portus::FetchResponse all = service.send("POST", "/api/trend-crawler/refresh");
    TENDENTIA_CHECK(all.status == 200);
    TENDENTIA_CHECK(Json::parse(all.body).at("result").at("ok") == Json(2));
    // 同じ話題は 1 枚にまとまる
    TENDENTIA_CHECK(service.get("/api/trend-crawler/map").at("map").at("tiles").items().size() ==
                    3);
    TENDENTIA_CHECK(service.send("POST", "/api/trend-crawler/refresh?source=none").status == 404);

    is_held = true;
    std::future<int> waiting = std::async(std::launch::async, [&] {
        return service.send("POST", "/api/trend-crawler/refresh?source=one").status;
    });
    while (!(service.get("/api/trend-crawler/overview").at("busy") == Json(true)))
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    TENDENTIA_CHECK(service.send("POST", "/api/trend-crawler/refresh").status == 409);
    release.set_value();
    TENDENTIA_CHECK(waiting.get() == 200);
}

TENDENTIA_TEST("ログインした人: 自分の好みと記録だけで作ったマップと傾向を返す") {
    access::GateOptions gate = local_gate();
    gate.find_user = [](const std::string& cookie) {
        return std::optional(access::SessionUser{.user_id = cookie, .display_name = std::nullopt});
    };
    gate.entrance = {.origin = "https://t.example.com", .hosts = {"t.example.com"}};
    std::atomic<bool> is_confirmed = true;
    RunningService service(
        std::move(gate), two_topics,
        [&](const portus::RequestContext& /*request*/, const access::SessionUser& /*user*/,
            std::string_view /*action*/,
            const std::function<portus::Reply()>& execute) -> support::Expected<portus::Reply> {
            if (!is_confirmed) return support::failure("revoked");
            return execute();
        });
    const auto send = [&](const std::string& method, const std::string& name,
                          const std::string& user, const std::string& body = {}) {
        return service.send_to("t.example.com", method, "/api/trend-crawler/" + name, body,
                               {{"origin", "https://t.example.com"},
                                {"content-type", "application/json"},
                                {"cookie", "td_session=" + user}});
    };
    TENDENTIA_CHECK(service.send("GET", "/api/trend-crawler/tendency").status == 401);
    const std::string click = R"({"key":"k","genre":"game","sourceId":"one","title":"話題"})";
    TENDENTIA_CHECK_TEXT(send("POST", "click", "a", click).body, R"({"ok":true})");
    TENDENTIA_CHECK_TEXT(send("GET", "access", "a").body,
                         R"({"canEdit":false,"canPersonalize":true,"user":{"displayName":null}})");
    const auto total = [&](const std::string& user) {
        return Json::parse(send("GET", "tendency", user).body).at("tendency").at("total");
    };
    TENDENTIA_CHECK(total("a") == Json(1));
    TENDENTIA_CHECK(total("b") == Json(0));

    const std::string prefs = R"({"genreWeights":{},"keywords":["犬"]})";
    TENDENTIA_CHECK_TEXT(send("PUT", "interest", "a", prefs).body, prefs);
    TENDENTIA_CHECK(Json::parse(send("GET", "map", "a").body).at("map").at("prefs") ==
                    Json::parse(prefs));
    TENDENTIA_CHECK(
        !(Json::parse(send("GET", "map", "b").body).at("map").at("prefs") == Json::parse(prefs)));
    is_confirmed = false;
    TENDENTIA_CHECK(send("GET", "map", "a").status == 503);
}

TENDENTIA_TEST("書き出し口: 位置の誤りは 400、知らない名前からは 403") {
    RunningService service(local_gate(), two_topics);
    TENDENTIA_CHECK(service.send("POST", "/api/trend-crawler/refresh").status == 200);
    TENDENTIA_CHECK(service.get("/api/sync/export").at("snapshots").items().size() == 2);
    TENDENTIA_CHECK(service.get("/api/sync/export?after=1").at("snapshots").items().size() == 1);
    for (const char* wrong : {"-1", "x", "1.5", "1e300"}) {
        TENDENTIA_CHECK(
            service.send("GET", std::string("/api/sync/export?after=") + wrong).status == 400);
    }
    TENDENTIA_CHECK(service.send_to("rebind.example", "GET", "/api/sync/export").status == 403);
}

TENDENTIA_TEST("ログインの口が無いとき、cookie を持って来た人を名無しとして扱わない") {
    const RunningService service;
    TENDENTIA_CHECK_TEXT(service.send("GET", "/api/session").body,
                         R"({"loginAvailable":false,"cernereUrl":null,"user":null})");
    TENDENTIA_CHECK(service.send("GET", "/api/session", {}, {{"cookie", "td_session=x"}}).status ==
                    403);
}

TENDENTIA_TEST("一覧の版: 設定か取得が変われば変わり、読むだけなら変わらない") {
    const testing::TempFolder folder;
    store::ConnectionPool pool(folder.path());
    const auto database = pool.borrow();
    const std::string first = app::data_version(*database);
    TENDENTIA_CHECK_TEXT(app::data_version(*pool.borrow()), first);
    trend_store::write_setting(*database, "trend_crawler.interest", "{}");
    TENDENTIA_CHECK(app::data_version(*database) != first);
    const std::string version = app::map_version(*database, std::nullopt, support::UtcTime());
    TENDENTIA_CHECK(version != app::map_version(*database, std::nullopt,
                                                support::UtcTime() + std::chrono::hours(1)));
    TENDENTIA_CHECK(version != app::map_version(*database, "u", support::UtcTime()));
}
