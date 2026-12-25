// Domain: service-runtime
#include "app/screen_api.h"

#include "app/reply.h"
#include "app/session_api.h"
#include "screens/list_screen.h"
#include "screens/map_presets.h"
#include "screens/map_screen.h"
#include "screens/outlook_screen.h"
#include "screens/page.h"
#include "screens/settings_screen.h"
#include "screens/tendency_screen.h"
#include "trend_store/settings.h"
#include "trend_store/tendency.h"

#include <portus/http_cookie.hpp>
#include <portus/json.hpp>
#include <portus/text.hpp>
#include <portus/web/net/url.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace tendentia::app {
namespace {

using portus::Reply;
using portus::markup::Html;

constexpr int kOk = 200;
constexpr int kBadRequest = 400;
constexpr int kForbidden = 403;
constexpr int kNotFound = 404;
constexpr const char* kSettingsAreClosed =
    "巡回の設定は、本社の Tendentia を動かす端末から変えます";
constexpr const char* kOutlookIsClosed = "見通しは、本社の Tendentia を動かす端末だけで見られます";

Reply html_reply(const Html& screen) {
    return {kOk, screen.str(), {{"content-type", "text/html; charset=utf-8"}}};
}

std::string query_text(const portus::RequestContext& request, const char* name) {
    return request.query_first(name).value_or("");
}

// 画面の幅。書かれていない、数でないときは、よくある幅
double map_width(const portus::RequestContext& request) {
    constexpr double kDefault = 1'000;
    constexpr double kMin = 280;
    constexpr double kMax = 4'000;
    const double width = portus::js_number(query_text(request, "width")).value_or(kDefault);
    return std::clamp(std::isfinite(width) && width > 0 ? width : kDefault, kMin, kMax);
}

screens::MapPresets presets_of(const portus::RequestContext& request) {
    const auto cookie = portus::get_cookie(request.headers, screens::kPresetsCookie);
    return cookie ? screens::read_presets(*cookie) : screens::default_presets();
}

void keep_presets(Reply& reply, const screens::MapPresets& presets, bool is_secure) {
    constexpr long long kOneYear = 365LL * 24 * 60 * 60;
    portus::SetCookieOptions options;
    options.path = "/";
    options.max_age = kOneYear;
    options.same_site = portus::CookieSameSite::lax;
    options.secure = is_secure;
    reply.headers.emplace_back("set-cookie",
                               portus::set_cookie_header(screens::kPresetsCookie,
                                                         screens::presets_text(presets), options));
}

// 読めなければ空のまま渡す。それぞれの検査が、間違いとして返す
portus::Json body_json(const std::string& body) {
    try {
        return portus::Json::parse(body);
    } catch (const portus::JsonError&) {
        return {};
    }
}

trend::CrawlerConfig config_of(lapilli::sqlite::Database& database) {
    support::Expected<trend::CrawlerConfig> config = trend_store::load_crawler_config(database);
    if (!config) throw std::runtime_error(config.error().message);
    return std::move(config).value();
}

} // namespace

ScreenApi::ScreenApi(ScreenApiOptions options) : options_(std::move(options)) {}

std::vector<portus::RouteDef> ScreenApi::routes() {
    std::vector<portus::RouteDef> routes;
    const auto add = [&](const char* http_method, const char* name, Method method) {
        routes.emplace_back(http_method, std::string("/screen/") + name, guarded(method))
            .without_body_merge();
    };
    add("GET", "account", &ScreenApi::get_account);
    add("GET", "tendency", &ScreenApi::get_tendency);
    add("GET", "map", &ScreenApi::get_map);
    add("GET", "list", &ScreenApi::get_list);
    add("GET", "outlook", &ScreenApi::get_outlook);
    add("PUT", "outlook/research", &ScreenApi::put_research);
    add("PUT", "outlook/x", &ScreenApi::put_x);
    add("GET", "settings", &ScreenApi::get_settings);
    add("GET", "settings/source", &ScreenApi::get_new_source);
    add("PUT", "settings", &ScreenApi::put_settings);
    add("GET", "{rest:*}", &ScreenApi::no_such_screen);
    return routes;
}

portus::Handler ScreenApi::guarded(Method method) {
    return [this, method](portus::RequestContext& request) {
        Call call{.http = request, .caller = options_.gate.decide(request)};
        Reply reply = call.caller.is_allowed ? (this->*method)(call)
                                             : error_reply(kForbidden, call.caller.reason);
        reply.headers.emplace_back("cache-control", "no-store");
        return reply;
    };
}

Reply ScreenApi::get_account(Call& call) {
    const SessionState session = current_session(call.http, options_.login);
    // 確かめられない間は、ログインもログアウトも出さない
    if (options_.login == nullptr || session.status == SessionStatus::Unconfirmed)
        return html_reply({});
    return html_reply(screens::account(
        {.cernere_url = options_.login->config.cernere_public_url,
         .user_name = session.user
                          ? std::optional(session.user->display_name.value_or("ログイン中"))
                          : std::nullopt}));
}

Reply ScreenApi::get_tendency(Call& call) {
    if (!call.caller.user) return html_reply({});
    return run_personal(
        options_.run_personal, call.http, call.caller.user,
        {.action = "tendentia.personal.tendency", .path = "/api/trend-crawler/tendency"}, [&] {
            return html_reply(screens::tendency_screen(trend_store::user_tendency(
                *options_.database.borrow(), call.caller.user->user_id, options_.clock())));
        });
}

// do があれば、保存したマップの選び方を変えてから描く。変えるのは、その人の cookie だけ
Reply ScreenApi::get_map(Call& call) {
    screens::MapPresets presets = presets_of(call.http);
    const std::string action = query_text(call.http, "do");
    screens::change_presets(presets, action, query_text(call.http, "value"));
    return run_personal(
        options_.run_personal, call.http, call.caller.user,
        {.action = "tendentia.personal.map", .path = "/api/trend-crawler/map"}, [&] {
            const std::optional<std::string> user_id =
                call.caller.user ? std::optional(call.caller.user->user_id) : std::nullopt;
            const trend::TrendMap map =
                options_.views.map(*options_.database.borrow(), user_id, options_.clock());
            Reply reply = html_reply(screens::map_screen(
                {.map = map,
                 .presets = presets,
                 .width = map_width(call.http),
                 .can_personalize = call.caller.can_edit || call.caller.user.has_value(),
                 .is_renaming = !query_text(call.http, "renaming").empty()}));
            const bool is_secure =
                options_.gate.is_public_host(call.http); // 公開の URL は https だけ
            if (!action.empty()) keep_presets(reply, presets, is_secure);
            return reply;
        });
}

Reply ScreenApi::get_list(Call& call) {
    const std::shared_ptr<const trend::Overview> overview =
        options_.views.overview(*options_.database.borrow());
    Reply reply = html_reply(
        screens::list_screen({.overview = *overview,
                              .genre = trend::genre_from_id(query_text(call.http, "genre")),
                              .can_edit = call.caller.can_edit}));
    const bool is_busy = options_.is_busy && options_.is_busy();
    reply.headers.emplace_back("x-tendentia-busy", is_busy ? "1" : "0");
    return reply;
}

// 解析は、公開の画面には出さない。変更できる端末だけに見せる
Reply ScreenApi::get_outlook(Call& call) {
    if (!options_.latest_outlook) return no_such_screen(call);
    if (!call.caller.can_edit) return error_reply(kForbidden, kOutlookIsClosed);
    const std::shared_ptr<const analysis::Outlook> outlook = options_.latest_outlook();
    std::optional<research::ResearchState> research;
    if (options_.research != nullptr) research = options_.research->read(options_.clock());
    std::optional<x_sample::XState> x;
    if (options_.x != nullptr) x = options_.x->read(options_.clock());
    screens::OutlookView view{.outlook = outlook.get(),
                              .research = research ? &*research : nullptr,
                              .x = x ? &*x : nullptr,
                              .source_names = {}};
    for (const trend::Source& source : config_of(*options_.database.borrow()).sources)
        view.source_names.emplace(source.id, source.name);
    return html_reply(screens::outlook_screen(view));
}

// 入れた仕事は、同じ PC の契約の枠を使って自動で動く。だから変更できる端末だけに限る
Reply ScreenApi::put_research(Call& call) {
    if (options_.research == nullptr) return no_such_screen(call);
    if (!call.caller.can_edit) return error_reply(kForbidden, kOutlookIsClosed);
    const support::Expected<research::ResearchSettings> settings =
        research::read_settings(body_json(call.http.body));
    if (!settings) return error_reply(kBadRequest, settings.error().message);
    options_.research->save(*settings);
    return html_reply(screens::research_form(options_.research->read(options_.clock())));
}

// 入れると、持ち主の契約に課金される。上限額が無ければ入れられない
Reply ScreenApi::put_x(Call& call) {
    if (options_.x == nullptr) return no_such_screen(call);
    if (!call.caller.can_edit) return error_reply(kForbidden, kOutlookIsClosed);
    const support::Expected<x_sample::XSettings> settings =
        x_sample::read_x_settings(body_json(call.http.body));
    if (!settings) return error_reply(kBadRequest, settings.error().message);
    options_.x->save(*settings);
    return html_reply(screens::x_form(options_.x->read(options_.clock())));
}

Reply ScreenApi::get_settings(Call& call) {
    if (!call.caller.can_edit) return error_reply(kForbidden, kSettingsAreClosed);
    return html_reply(screens::settings_screen(config_of(*options_.database.borrow())));
}

Reply ScreenApi::get_new_source(Call& call) {
    if (!call.caller.can_edit) return error_reply(kForbidden, kSettingsAreClosed);
    return html_reply(screens::source_row(screens::new_source()));
}

Reply ScreenApi::put_settings(Call& call) {
    support::Expected<trend::CrawlerConfig> config =
        screens::read_settings(body_json(call.http.body));
    if (!config) return error_reply(kBadRequest, config.error().message);
    return html_reply(screens::settings_screen(
        trend_store::save_crawler_config(*options_.database.borrow(), std::move(config).value())));
}

Reply ScreenApi::no_such_screen(Call& /*call*/) { return error_reply(kNotFound, "not found"); }

} // namespace tendentia::app
