// Domain: service-runtime
#include "app/trend_api.h"

#include "app/reply.h"
#include "trend/crawler_config.h"
#include "trend/interest_shape.h"
#include "trend/view_json.h"
#include "trend_store/clicks.h"
#include "trend_store/settings.h"
#include "trend_store/tendency.h"

#include <portus/json.hpp>
#include <portus/web/text/shape_check.hpp>

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace tendentia::app {
namespace {

using portus::Json;
using portus::Reply;
using portus::web::js::ShapeChecker;

constexpr int kBadRequest = 400;
constexpr int kUnauthorized = 401;
constexpr int kForbidden = 403;
constexpr int kNotFound = 404;
constexpr int kConflict = 409;
constexpr int kUnavailable = 503;

// JSON でなければ null。形の検査が、間違いとして返す
Json written_json(const portus::RequestContext& request) {
    try {
        return Json::parse(request.body);
    } catch (const portus::JsonError&) {
        return {};
    }
}

Reply shape_error(std::string_view message, const ShapeChecker& check) {
    return json_reply(
        Json::object({{"error", std::string(message)}, {"issues", Json(check.issues())}}),
        kBadRequest);
}

// 読めない設定や、終われなかった巡回は、サービスの失敗 (500) として扱う
template <class T>
T value_or_throw(support::Expected<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}

std::optional<std::string> id_of(const std::optional<access::SessionUser>& user) {
    return user ? std::optional(user->user_id) : std::nullopt;
}

Json user_json(const access::SessionUser& user) {
    return Json::object({{"displayName", user.display_name ? Json(*user.display_name) : Json()}});
}

} // namespace

TrendApi::TrendApi(TrendApiOptions options) : options_(std::move(options)) {}

std::vector<portus::RouteDef> TrendApi::routes() {
    using enum access::Scope;
    std::vector<portus::RouteDef> routes;
    const auto add = [&](const char* http_method, const std::string& name, Method method,
                         access::Scope scope = Site) {
        routes.emplace_back(http_method, "/api/trend-crawler/" + name, guarded(method, scope))
            .without_body_merge();
    };
    add("GET", "access", &TrendApi::get_access);
    add("GET", "tendency", &TrendApi::get_tendency);
    add("GET", "config", &TrendApi::get_config);
    add("PUT", "config", &TrendApi::put_config);
    add("GET", "overview", &TrendApi::get_overview);
    add("GET", "map", &TrendApi::get_map);
    add("GET", "interest", &TrendApi::get_interest);
    add("PUT", "interest", &TrendApi::put_interest, Personal);
    add("POST", "click", &TrendApi::post_click, Personal);
    add("POST", "refresh", &TrendApi::post_refresh);
    for (const char* http_method : {"GET", "POST", "PUT", "DELETE", "PATCH"})
        add(http_method, "{rest:*}", &TrendApi::no_such_route);
    return routes;
}

portus::Handler TrendApi::guarded(Method method, access::Scope scope) {
    return [this, method, scope](portus::RequestContext& request) {
        access::Decision decision = options_.gate.decide(request, scope);
        Call call{.http = request, .caller = std::move(decision)};
        Reply reply = call.caller.is_allowed ? (this->*method)(call)
                                             : error_reply(kForbidden, call.caller.reason);
        reply.headers.emplace_back("cache-control", "no-store");
        return reply;
    };
}

Reply TrendApi::personal(Call& call, std::string_view action,
                         const std::function<Reply()>& execute) {
    if (!call.caller.user) return execute();
    if (!options_.run_personal)
        throw std::logic_error("ログインした人の操作を確かめる口が渡されていません");
    support::Expected<Reply> reply =
        options_.run_personal(call.http, *call.caller.user, action, execute);
    if (!reply) {
        return error_reply(kUnavailable,
                           "本人の操作を確認できません。ログインをやり直してください");
    }
    return std::move(reply).value();
}

bool TrendApi::is_busy() const {
    return options_.crawler != nullptr && options_.crawler->is_busy();
}

Reply TrendApi::get_access(Call& call) {
    return personal(call, "tendentia.personal.access", [&] {
        const access::Decision& caller = call.caller;
        return json_reply(
            Json::object({{"canEdit", caller.can_edit},
                          {"canPersonalize", caller.can_edit || caller.user.has_value()},
                          {"user", caller.user ? user_json(*caller.user) : Json()}}));
    });
}

Reply TrendApi::get_tendency(Call& call) {
    if (!call.caller.user)
        return error_reply(kUnauthorized, "ログインすると自分の好みの傾向を見られます");
    return personal(call, "tendentia.personal.tendency", [&] {
        const trend_store::Tendency tendency = trend_store::user_tendency(
            *options_.database.borrow(), call.caller.user->user_id, options_.clock());
        return json_reply(Json::object({{"tendency", trend_store::to_json(tendency)}}));
    });
}

Reply TrendApi::get_config(Call& /*call*/) {
    return json_reply(trend::to_json(
        value_or_throw(trend_store::load_crawler_config(*options_.database.borrow()))));
}

Reply TrendApi::put_config(Call& call) {
    ShapeChecker check;
    std::optional<trend::CrawlerConfig> config =
        trend::read_crawler_config(written_json(call.http), check);
    if (!config) return shape_error("invalid trend-crawler config", check);
    return json_reply(trend::to_json(
        trend_store::save_crawler_config(*options_.database.borrow(), *std::move(config))));
}

Reply TrendApi::get_overview(Call& /*call*/) {
    return json_text_reply(views_.overview_body(*options_.database.borrow(), is_busy()));
}

Reply TrendApi::get_map(Call& call) {
    return personal(call, "tendentia.personal.map", [&] {
        return json_text_reply(views_.map_body(*options_.database.borrow(), id_of(call.caller.user),
                                               is_busy(), options_.clock()));
    });
}

Reply TrendApi::get_interest(Call& call) {
    return personal(call, "tendentia.personal.interest.read", [&] {
        const auto database = options_.database.borrow();
        const std::optional<access::SessionUser>& user = call.caller.user;
        return json_reply(
            trend::to_json(user ? trend_store::load_user_prefs(*database, user->user_id)
                                : trend_store::load_interest_prefs(*database)));
    });
}

// ログインした人は自分の分を、そうでなければ (同じ端末から) サイトの既定を書き換える
Reply TrendApi::put_interest(Call& call) {
    ShapeChecker check;
    const std::optional<trend::InterestPrefs> prefs =
        trend::read_interest_prefs(written_json(call.http), check);
    if (!prefs) return shape_error("invalid interest prefs", check);
    return personal(call, "tendentia.personal.interest.write", [&] {
        const auto database = options_.database.borrow();
        const std::optional<access::SessionUser>& user = call.caller.user;
        return json_reply(trend::to_json(
            user ? trend_store::save_user_prefs(*database, user->user_id, *prefs, options_.clock())
                 : trend_store::save_interest_prefs(*database, *prefs)));
    });
}

Reply TrendApi::post_click(Call& call) {
    ShapeChecker check;
    const std::optional<trend::ClickInput> click =
        trend::read_click_input(written_json(call.http), check);
    if (!click) return shape_error("invalid click", check);
    return personal(call, "tendentia.personal.click", [&] {
        const auto database = options_.database.borrow();
        if (call.caller.user) {
            trend_store::record_user_click(*database, call.caller.user->user_id, *click,
                                           options_.clock());
        } else {
            trend_store::record_click(*database, *click, options_.clock());
        }
        return json_reply(Json::object({{"ok", true}}));
    });
}

// 巡回が終わるまで応答を待たせる (Node 版と同じ)。巡回は 1 つずつなので、待つスレッドも 1 つだけ
Reply TrendApi::post_refresh(Call& call) {
    std::optional<std::string> source_id = call.http.query_first("source");
    if (source_id && source_id->empty()) source_id.reset();
    if (source_id) {
        const trend::CrawlerConfig config =
            value_or_throw(trend_store::load_crawler_config(*options_.database.borrow()));
        if (trend::find_source(config, *source_id) == nullptr)
            return error_reply(kNotFound, "unknown source");
    }
    if (options_.crawler == nullptr)
        return error_reply(kForbidden, "この Tendentia は巡回しません");
    std::optional<std::future<crawl::CrawlWorker::Result>> crawling =
        options_.crawler->request(std::move(source_id));
    if (!crawling) return error_reply(kConflict, "trend crawl already running");
    const crawl::CrawlResult result = value_or_throw(crawling->get());
    return json_reply(Json::object(
        {{"result", crawl::to_json(result)},
         {"overview", trend::to_json(*views_.overview(*options_.database.borrow()))}}));
}

Reply TrendApi::no_such_route(Call& call) {
    return access::is_reading(call.http.method) ? error_reply(kNotFound, "not found")
                                                : text_reply(kNotFound, "404 Not Found");
}

} // namespace tendentia::app
