// Domain: service-runtime
// ログインを、偽の Cernere (この端末の HTTP) を相手に通しで試す
#include "access/gate.h"
#include "app/screen_api.h"
#include "app/session_api.h"
#include "app/trend_api.h"
#include "login/login_config.h"
#include "login/login_service.h"
#include "login/pending_logins.h"
#include "store/connection_pool.h"
#include "support/utc_time.h"
#include "testing.h"

#include <portus/event_loop.hpp>
#include <portus/http.hpp>
#include <portus/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <future>
#include <iterator>
#include <latch>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tendentia;
using namespace std::chrono_literals;
using portus::Json;
using portus::Reply;

const std::string kVerifier(43, 'v');
const std::string kState(43, 's');
constexpr const char* kSelf = "https://td.example.com";
constexpr const char* kClick = R"({"key":"x","genre":"tech","sourceId":"s"})";

struct Call {
    std::string action;
    Json body;
};

// 本物と同じく、コードは 1 度だけ使え、結び付けたセッションの値でしか答えない
class FakeCernere {
public:
    struct Grant {
        std::string name;
        std::string project = "tendentia";
        std::string binding;
        support::UtcTime expires_at;
        bool is_revoked = false;
    };
    struct Pause {
        std::latch entered{1};
        std::latch release{1};
    };

    FakeCernere() {
        portus::HttpServerOptions options;
        options.routes.emplace_back("POST", "/api/auth/{rest:*}",
                                    [this](portus::RequestContext& r) { return answer(r); });
        http_.emplace(loop_.loop(), std::move(options));
        loop_.loop().dispatch_sync([&] { port_ = http_->listen(0); });
    }
    ~FakeCernere() { http_->close(); }
    FakeCernere(const FakeCernere&) = delete;
    FakeCernere& operator=(const FakeCernere&) = delete;

    [[nodiscard]] std::string url() const { return "http://127.0.0.1:" + std::to_string(port_); }
    [[nodiscard]] int count(std::string_view action) {
        const std::scoped_lock lock(mutex_);
        return static_cast<int>(std::ranges::count(calls_, action, &Call::action));
    }
    [[nodiscard]] Json last_body(std::string_view action, std::string_view operation) {
        const std::scoped_lock lock(mutex_);
        for (const Call& call : calls_)
            if (call.action == action && call.body.at("action") == Json(std::string(operation)))
                return call.body;
        return {};
    }
    void change(const std::string& code, const std::function<void(Grant&)>& change) {
        const std::scoped_lock lock(mutex_);
        change(grants_.at(code));
    }
    [[nodiscard]] bool is_revoked(const std::string& code) {
        const std::scoped_lock lock(mutex_);
        return grants_.at(code).is_revoked;
    }
    void fail(const std::string& action) {
        const std::scoped_lock lock(mutex_);
        failing_ = action;
    }
    // 次にその要求が来たら、release されるまで答えない
    [[nodiscard]] std::shared_ptr<Pause> pause(const std::string& action) {
        const std::scoped_lock lock(mutex_);
        paused_action_ = action;
        pause_ = std::make_shared<Pause>();
        return pause_;
    }

private:
    Reply answer(const portus::RequestContext& request) {
        const std::string action = request.path.substr(request.path.rfind('/') + 1);
        const Json body = Json::parse(request.body);
        std::shared_ptr<Pause> pause;
        {
            const std::scoped_lock lock(mutex_);
            calls_.push_back({.action = action, .body = body});
            if (action == paused_action_) pause = std::exchange(pause_, nullptr);
        }
        if (pause) {
            pause->entered.count_down();
            pause->release.wait();
        }
        const std::scoped_lock lock(mutex_);
        if (action == failing_) return Reply(503);
        if (action == "login") return log_in(body);
        if (request.headers.get("authorization") != "Bearer project-credential") return Reply(401);
        return action == "exchange" ? exchange(body) : serve(action, body);
    }
    static Reply log_in(const Json& body) {
        if (body.dump() !=
            R"({"grant_type":"project_credentials","client_id":"td-client","client_secret":"test-only"})")
            return Reply(401);
        return portus::json(Json::object({{"accessToken", "project-credential"},
                                          {"tokenType", "project"},
                                          {"expiresIn", 300},
                                          {"project", Json::object({{"key", "tendentia"}})}}));
    }
    static Json user_json(const std::string& name) {
        return Json::object(
            {{"id", name}, {"displayName", name}, {"email", Json()}, {"role", "user"}});
    }
    Reply exchange(const Json& body) {
        const std::string code = body.at("code").as_string();
        if (body.at("code_verifier") != Json(kVerifier) || grants_.contains(code))
            return Reply(401);
        Grant grant;
        grant.name = code;
        grant.expires_at = support::current_time() + 10min;
        if (code == "other-project") grant.project = "another";
        if (code == "too-long") grant.expires_at += 10min;
        grants_.emplace(code, grant);
        return portus::json(Json::object({{"projectToken", code}, {"user", user_json(code)}}));
    }
    Reply serve(const std::string& action, const Json& body) {
        const auto found = grants_.find(body.at("projectToken").as_string());
        if (found == grants_.end() || found->second.is_revoked) return Reply(401);
        Grant& grant = found->second;
        const std::string binding = body.at("sessionBinding").as_string();
        if (action == "bind") grant.binding = binding;
        if (binding != grant.binding) return Reply(401);
        if (action == "revoke") {
            grant.is_revoked = true;
            return portus::json(Json::object({{"revoked", true}}));
        }
        const bool is_empty = body.at("contentDigest") == Json(login::sha256_base64url(""));
        const Json risk(is_empty ? "sensitive_read" : "important");
        if (action == "authorize")
            return portus::json(Json::object(
                {{"permit", std::string(43, 'p')}, {"expiresIn", 30}, {"risk", risk}}));
        if (action == "consume")
            return portus::json(Json::object(
                {{"allowed", true}, {"requestId", body.at("requestId")}, {"risk", risk}}));
        return portus::json(Json::object({{"user", user_json(grant.name)},
                                          {"projectKey", grant.project},
                                          {"expiresAt", support::iso_text(grant.expires_at)}}));
    }

    std::mutex mutex_;
    std::vector<Call> calls_;
    std::map<std::string, Grant> grants_;
    std::string failing_;
    std::string paused_action_;
    std::shared_ptr<Pause> pause_;
    portus::LoopThread loop_;
    std::optional<portus::HttpServer> http_;
    int port_ = 0;
};

struct Attempt {
    std::string nonce;
    std::string cookie;

    [[nodiscard]] std::string completion(const std::string& code,
                                         const std::string& verifier = kVerifier,
                                         const std::string& state = kState) const {
        return Json::object(
                   {{"code", code}, {"nonce", nonce}, {"state", state}, {"verifier", verifier}})
            .dump();
    }
};

// 公開の URL を持つ viewer
class Viewer {
public:
    Viewer()
        : login_({.cernere_url = cernere.url(),
                  .cernere_public_url = "https://cr.example.com",
                  .client_id = "td-client",
                  .client_secret = "test-only"}),
          pool_(folder_.path()),
          gate_(gate_options()),
          trend_({.database = pool_,
                  .gate = gate_,
                  .views = views_,
                  .crawler = nullptr,
                  .run_personal = app::personal_runner(login_)}),
          screens_({.database = pool_,
                    .gate = gate_,
                    .views = views_,
                    .login = &login_,
                    .run_personal = app::personal_runner(login_),
                    .is_busy = {}}),
          router_(routes()) {}

    Reply send(const std::string& method, const std::string& path, const std::string& cookie = {},
               const std::string& body = {}, const std::string& origin = kSelf) const {
        const std::optional<portus::RouteMatch> match = router_.match(method, path);
        portus::RequestContext request;
        request.method = method;
        request.path = path;
        request.target = path;
        request.remote_addr = "192.0.2.9";
        request.body = body;
        request.headers.add("host", "td.example.com");
        request.headers.add("content-type", "application/json");
        if (!origin.empty()) request.headers.add("origin", origin);
        if (!cookie.empty()) request.headers.add("cookie", cookie);
        return match->def->handler(request);
    }
    [[nodiscard]] Attempt start(const std::string& cookie = {}) const {
        const std::string body =
            Json::object({{"state", kState}, {"challenge", login::sha256_base64url(kVerifier)}})
                .dump();
        const Reply reply = send("POST", "/api/session/login/start", cookie, body);
        TENDENTIA_CHECK(reply.status == 200);
        return {.nonce = Json::parse(reply.body).at("nonce").as_string(),
                .cookie = cookie_in(reply, "td_login_nonce")};
    }
    [[nodiscard]] Reply complete(const Attempt& attempt, const std::string& body) const {
        return send("POST", "/api/session/login/complete", attempt.cookie, body);
    }
    // "td_session=…" を返す
    [[nodiscard]] std::string log_in(const std::string& name) const {
        const Attempt attempt = start();
        const Reply reply = complete(attempt, attempt.completion(name));
        TENDENTIA_CHECK(reply.status == 200);
        return cookie_in(reply, "td_session");
    }
    static std::string cookie_in(const Reply& reply, const std::string& name) {
        for (const auto& [header, value] : reply.headers)
            if (header == "set-cookie" && value.starts_with(name + "="))
                return value.substr(0, value.find(';'));
        return {};
    }
    [[nodiscard]] std::int64_t clicks() {
        const auto database = pool_.borrow();
        auto query = database->prepare("SELECT COUNT(*) FROM user_clicks");
        return query.step() ? query.column_int64(0) : -1;
    }
    [[nodiscard]] login::LoginService& login() { return login_; }

    FakeCernere cernere;

private:
    [[nodiscard]] access::GateOptions gate_options() {
        access::GateOptions options;
        options.entrance = {.origin = kSelf, .hosts = {"td.example.com"}};
        options.is_read_only = true;
        options.find_user = [this](const std::string& session) {
            return login_.sessions.check(session);
        };
        options.machine_names = [] { return access::MachineNames(); };
        return options;
    }
    [[nodiscard]] std::vector<portus::RouteDef> routes() {
        std::vector<portus::RouteDef> routes = trend_.routes();
        std::ranges::move(screens_.routes(), std::back_inserter(routes));
        std::ranges::move(app::session_routes(gate_, &login_), std::back_inserter(routes));
        return routes;
    }

    login::LoginService login_;
    testing::TempFolder folder_;
    store::ConnectionPool pool_;
    access::Gate gate_;
    app::ViewCache views_;
    app::TrendApi trend_;
    app::ScreenApi screens_;
    portus::Router router_;
};

std::string session_of(const std::string& cookie) { return cookie.substr(cookie.find('=') + 1); }

} // namespace

TENDENTIA_TEST("ログインの設定: 4 つそろえば読み、一部だけや https でないものは断る") {
    const auto read = [](std::map<std::string, std::string> values) {
        return login::read_login_config([values = std::move(values)](const std::string& name) {
            const auto found = values.find(name);
            return found == values.end() ? std::nullopt : std::optional(found->second);
        });
    };
    std::map<std::string, std::string> all{
        {"CERNERE_URL", "http://127.0.0.1:8080"},
        {"TENDENTIA_CERNERE_PUBLIC_URL", "https://cr.example.com"},
        {"CERNERE_PROJECT_CLIENT_ID", "id"},
        {"CERNERE_PROJECT_CLIENT_SECRET", "secret"}};
    TENDENTIA_CHECK(read({}) && !*read({}));
    TENDENTIA_CHECK(read(all) && (*read(all))->client_id == "id");
    TENDENTIA_CHECK(!read({{"CERNERE_URL", "https://cr.example.com"}}));
    for (const auto& [name, wrong] : std::map<std::string, std::string>{
             {"CERNERE_URL", "http://cr.example.com"},
             {"TENDENTIA_CERNERE_PUBLIC_URL", "https://cr.example.com/"}}) {
        std::map<std::string, std::string> changed = all;
        changed[name] = wrong;
        TENDENTIA_CHECK(!read(changed));
    }
}

TENDENTIA_TEST("ログイン: 乱数の cookie だけを渡し、本人の名前を返す") {
    const Viewer viewer;
    TENDENTIA_CHECK_TEXT(
        viewer.send("GET", "/api/session").body,
        R"({"loginAvailable":true,"cernereUrl":"https://cr.example.com","user":null})");
    const Attempt attempt = viewer.start();
    const Reply reply = viewer.complete(attempt, attempt.completion("alice"));
    TENDENTIA_CHECK_TEXT(reply.body, R"({"user":{"displayName":"alice"}})");
    std::vector<std::string> cookies;
    for (const auto& [name, value] : reply.headers)
        if (name == "set-cookie") cookies.push_back(value);
    TENDENTIA_CHECK(cookies.size() == 2);
    TENDENTIA_CHECK(login::is_token_shape(session_of(viewer.cookie_in(reply, "td_session"))));
    TENDENTIA_CHECK(cookies[0].ends_with("; Path=/; HttpOnly; Secure; SameSite=Strict"));
    TENDENTIA_CHECK_TEXT(cookies[1], "td_login_nonce=; Max-Age=0; Path=/api/session; Secure");
    TENDENTIA_CHECK_TEXT(
        viewer.send("GET", "/api/session", viewer.cookie_in(reply, "td_session")).body,
        R"({"loginAvailable":true,"cernereUrl":"https://cr.example.com","user":{"displayName":"alice"}})");
}

TENDENTIA_TEST("途中の試み: 値が 1 つでも違えば、交換せずに終わる。同じ試みは 1 度だけ") {
    Viewer viewer;
    const auto status_of = [&](const Attempt& attempt, const std::string& body) {
        return viewer.complete(attempt, body).status;
    };
    for (const std::string wrong : {"verifier", "state", "nonce"}) {
        Attempt attempt = viewer.start();
        const std::string good = attempt.completion("alice");
        const std::string other(43, 'x');
        Attempt changed = attempt;
        if (wrong == "nonce") changed.nonce = other;
        const std::string bad = changed.completion("alice", wrong == "verifier" ? other : kVerifier,
                                                   wrong == "state" ? other : kState);
        TENDENTIA_CHECK(status_of(attempt, bad) == 403);
        TENDENTIA_CHECK(status_of(attempt, good) == 403);
    }
    const Attempt broken = viewer.start();
    TENDENTIA_CHECK(status_of(broken, "{}") == 400);
    TENDENTIA_CHECK(status_of(broken, broken.completion("alice")) == 403);
    TENDENTIA_CHECK(viewer.send("POST", "/api/session/login/start", {}, "{}").status == 400);
    TENDENTIA_CHECK(viewer.cernere.count("exchange") == 0);
    for (const char* code : {"other-project", "too-long"}) {
        const Attempt attempt = viewer.start();
        TENDENTIA_CHECK(status_of(attempt, attempt.completion(code)) == 503);
        TENDENTIA_CHECK(viewer.cernere.is_revoked(code));
    }
}

TENDENTIA_TEST("途中の試み: 時間切れと、取り消したものは使えない") {
    support::UtcTime now{};
    login::PendingLogins pending([&] { return now; });
    const std::string challenge = login::sha256_base64url(kVerifier);
    const auto first = pending.start({}, challenge, kState).value();
    const auto attempt = pending.take(first.owner, first.nonce, kState, kVerifier);
    TENDENTIA_CHECK(attempt && pending.is_current(first.owner, attempt));
    TENDENTIA_CHECK(!pending.take(first.owner, first.nonce, kState, kVerifier));
    pending.cancel_nonce(first.nonce);
    bool is_closed = false;
    TENDENTIA_CHECK(!pending.is_current(first.owner, attempt));
    TENDENTIA_CHECK(!pending.finish(first.owner, attempt, [&] { is_closed = true; }) && is_closed);
    const auto late = pending.start({}, challenge, kState).value();
    now += 5min;
    TENDENTIA_CHECK(!pending.take(late.owner, late.nonce, kState, kVerifier));
}

TENDENTIA_TEST("本人の読み書き: 受け取った本文のままで許可を取り、人ごとに分かれる") {
    Viewer viewer;
    const std::string alice = viewer.log_in("alice");
    const std::string bob = viewer.log_in("bob");
    const std::string path = "/api/trend-crawler/interest";
    const std::string body = R"({ "genreWeights": {"music":3}, "keywords": ["ライブ"] })";
    TENDENTIA_CHECK(viewer.send("PUT", path, alice, body).status == 200);
    TENDENTIA_CHECK_TEXT(viewer.send("GET", path, alice).body,
                         R"({"genreWeights":{"music":3},"keywords":["ライブ"]})");
    TENDENTIA_CHECK(viewer.send("GET", path, bob).body != viewer.send("GET", path, alice).body);
    const Json permit = viewer.cernere.last_body("authorize", "tendentia.personal.interest.write");
    TENDENTIA_CHECK_TEXT(permit.at("resource").as_string(), "self:" + path);
    TENDENTIA_CHECK_TEXT(permit.at("contentDigest").as_string(), login::sha256_base64url(body));
    TENDENTIA_CHECK(viewer.send("GET", "/api/trend-crawler/tendency").status == 401);
    // サイトの設定は、ログインしても変えられない
    TENDENTIA_CHECK(viewer.send("PUT", "/api/trend-crawler/config", alice, "{}").status == 403);
    TENDENTIA_CHECK(viewer.cernere.count("login") == 1); // サービスの資格は使い回す
}

TENDENTIA_TEST("画面の部品: 本人の分は、登録してある API の操作として許可を取る") {
    Viewer viewer;
    TENDENTIA_CHECK(viewer.send("GET", "/screen/account")
                        .body.contains("data-login=\"https://cr.example.com\""));
    TENDENTIA_CHECK(!viewer.send("GET", "/screen/map").body.contains("data-prefs"));
    const std::string cookie = viewer.log_in("alice");
    TENDENTIA_CHECK(viewer.send("GET", "/screen/account", cookie).body.contains("alice さん"));
    TENDENTIA_CHECK(viewer.send("GET", "/screen/map", cookie).body.contains("data-prefs"));
    TENDENTIA_CHECK(viewer.send("GET", "/screen/tendency", cookie).body.contains("あなたの傾向"));
    for (const std::string name : {"map", "tendency"}) {
        const Json permit = viewer.cernere.last_body("authorize", "tendentia.personal." + name);
        TENDENTIA_CHECK_TEXT(permit.at("resource").as_string(), "self:/api/trend-crawler/" + name);
    }
    viewer.cernere.fail("consume");
    TENDENTIA_CHECK(viewer.send("GET", "/screen/map", cookie).status == 503);
    const std::string other = viewer.log_in("bob");
    TENDENTIA_CHECK(viewer.send("GET", "/screen/account", other).body.empty());

    // 切れたログインの人には、やり直すボタンを出す
    TENDENTIA_CHECK(viewer.send("GET", "/screen/map", "td_session=gone").status == 403);
    TENDENTIA_CHECK(
        viewer.send("GET", "/screen/account", "td_session=gone").body.contains("data-login"));
}

TENDENTIA_TEST("ログアウト: ほかのサイトからは断り、終わったら同じ cookie は使えない") {
    Viewer viewer;
    const std::string cookie = viewer.log_in("alice");
    for (const char* origin : {"", "https://evil.example"}) {
        TENDENTIA_CHECK(viewer.send("POST", "/api/session/logout", cookie, "{}", origin).status ==
                        403);
    }
    TENDENTIA_CHECK(viewer.send("POST", "/api/session/logout", cookie, "{}").status == 200);
    TENDENTIA_CHECK(viewer.cernere.is_revoked("alice"));
    TENDENTIA_CHECK(viewer.send("GET", "/api/trend-crawler/tendency", cookie).status == 403);
    TENDENTIA_CHECK(viewer.send("GET", "/api/session", cookie).status == 403);

    // 失効を確かめられなくても、こちらのログインは終わる
    const std::string other = viewer.log_in("bob");
    viewer.cernere.fail("revoke");
    TENDENTIA_CHECK(viewer.send("POST", "/api/session/logout", other, "{}").status == 503);
    TENDENTIA_CHECK(viewer.send("GET", "/api/session", other).status == 403);
}

TENDENTIA_TEST("Cernere に確かめられなければ、前の答えを使わずに断る") {
    Viewer viewer;
    using Change = std::function<void(FakeCernere::Grant&)>;
    const std::map<std::string, Change> changes{
        {"expired", [](auto& grant) { grant.expires_at = support::current_time() - 1ms; }},
        {"longer", [](auto& grant) { grant.expires_at += 1min; }},
        {"revoked", [](auto& grant) { grant.is_revoked = true; }},
        {"renamed", [](auto& grant) { grant.name = "someone"; }},
        {"moved", [](auto& grant) { grant.project = "another"; }}};
    for (const auto& [code, change] : changes) {
        const std::string cookie = viewer.log_in(code);
        viewer.cernere.change(code, change);
        TENDENTIA_CHECK(viewer.send("GET", "/api/trend-crawler/tendency", cookie).status == 403);
    }
    const std::string cookie = viewer.log_in("alice");
    viewer.cernere.fail("check");
    TENDENTIA_CHECK(viewer.send("GET", "/api/session", cookie).status == 403);
    viewer.cernere.fail("");
    TENDENTIA_CHECK(viewer.send("POST", "/api/trend-crawler/click", cookie, kClick).status == 403);

    const int checks = viewer.cernere.count("check");
    const std::string unknown = "td_session=" + std::string(43, 'x');
    TENDENTIA_CHECK(viewer.send("GET", "/api/session", unknown).status == 403);
    TENDENTIA_CHECK(viewer.cernere.count("check") == checks); // 知らない値では通信しない
}

TENDENTIA_TEST("許可を取っている間にログアウトしたら、書かない") {
    Viewer viewer;
    const std::string cookie = viewer.log_in("alice");
    const auto pause = viewer.cernere.pause("consume");
    std::future<Reply> click = std::async(std::launch::async, [&] {
        return viewer.send("POST", "/api/trend-crawler/click", cookie, kClick);
    });
    pause->entered.wait();
    TENDENTIA_CHECK(viewer.login().sessions.revoke(session_of(cookie)));
    pause->release.count_down();
    TENDENTIA_CHECK(click.get().status == 503);
    TENDENTIA_CHECK(viewer.clicks() == 0);
}

TENDENTIA_TEST("書き始めたあとの失敗は、そのまま伝え、やり直さず、ログインも残す") {
    Viewer viewer;
    const std::string cookie = viewer.log_in("alice");
    const login::ServiceOperation operation{.action = "tendentia.personal.click",
                                            .resource = "self:/api/trend-crawler/click",
                                            .risk = login::OperationRisk::Important,
                                            .body = kClick};
    int executed = 0;
    bool has_thrown = false;
    try {
        (void)viewer.login().sessions.run(session_of(cookie), "alice", operation, [&] {
            ++executed;
            throw std::runtime_error("書けたか分からない");
        });
    } catch (const std::runtime_error&) {
        has_thrown = true;
    }
    TENDENTIA_CHECK(has_thrown && executed == 1 && viewer.cernere.count("consume") == 1);
    TENDENTIA_CHECK(viewer.login().sessions.check(session_of(cookie)).has_value());
    // ほかの人の名前では動かない
    TENDENTIA_CHECK(
        !viewer.login().sessions.run(session_of(cookie), "bob", operation, [&] { ++executed; }));
    TENDENTIA_CHECK(executed == 1);
}

TENDENTIA_TEST("交換の間にログアウトしたら、ログインさせずに失効を頼む。2 つ同時でも交換は 1 度") {
    Viewer viewer;
    const Attempt attempt = viewer.start();
    const auto pause = viewer.cernere.pause("bind");
    std::future<Reply> completion = std::async(
        std::launch::async, [&] { return viewer.complete(attempt, attempt.completion("alice")); });
    pause->entered.wait();
    TENDENTIA_CHECK(viewer.complete(attempt, attempt.completion("alice")).status == 403);
    TENDENTIA_CHECK(viewer.send("POST", "/api/session/logout", attempt.cookie, "{}").status == 200);
    pause->release.count_down();
    const Reply reply = completion.get();
    TENDENTIA_CHECK(reply.status == 503);
    TENDENTIA_CHECK_TEXT(viewer.cookie_in(reply, "td_session"), "");
    TENDENTIA_CHECK(viewer.cernere.is_revoked("alice"));
    TENDENTIA_CHECK(viewer.cernere.count("exchange") == 1);
}

TENDENTIA_TEST("応答を受け取れなかった画面は、出来上がったログインも取り消せる") {
    Viewer viewer;
    const Attempt attempt = viewer.start();
    const Reply reply = viewer.complete(attempt, attempt.completion("alice"));
    const std::string session = session_of(viewer.cookie_in(reply, "td_session"));
    TENDENTIA_CHECK(viewer.login().sessions.check(session).has_value());
    const std::string body = Json::object({{"nonce", attempt.nonce}}).dump();
    TENDENTIA_CHECK(viewer.send("POST", "/api/session/login/cancel", {}, body).status == 200);
    TENDENTIA_CHECK(!viewer.login().sessions.check(session).has_value());
    TENDENTIA_CHECK(viewer.cernere.is_revoked("alice"));
    TENDENTIA_CHECK(viewer.send("POST", "/api/session/login/cancel", {}, "{}").status == 400);

    // ログインし直すと、前のログインは終わる
    const std::string old = viewer.log_in("bob");
    (void)viewer.start(old);
    TENDENTIA_CHECK(!viewer.login().sessions.check(session_of(old)).has_value());
}
