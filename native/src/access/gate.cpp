// Domain: service-runtime
#include "access/gate.h"

#include <portus/http_cookie.hpp>
#include <portus/text.hpp>

#include <algorithm>
#include <array>
#include <utility>

namespace tendentia::access {
namespace {

constexpr const char* kUnknownEntrance = "この端末か公開 URL からだけ開けます";
constexpr const char* kLoginToRecord = "ログインすると自分の好みを記録できます";
constexpr const char* kOtherSite = "別のサイトからの要求は受け付けません";

// 本人の分を返す読み取り
constexpr std::array<std::string_view, 6> kPersonalReads{"/api/trend-crawler/access",
                                                         "/api/trend-crawler/map",
                                                         "/api/trend-crawler/interest",
                                                         "/api/trend-crawler/tendency",
                                                         "/screen/map",
                                                         "/screen/tendency"};

Decision allow(bool can_edit) {
    return {.is_allowed = true, .can_edit = can_edit, .user = std::nullopt, .reason = {}};
}

Decision refuse(std::string reason) {
    return {
        .is_allowed = false, .can_edit = false, .user = std::nullopt, .reason = std::move(reason)};
}

bool is_json(const portus::RequestContext& request) {
    const std::string type = request.headers.get("content-type");
    return portus::ecma_trim(std::string_view(type).substr(0, type.find(';'))) ==
           "application/json";
}

} // namespace

bool is_reading(std::string_view method) { return method == "GET" || method == "HEAD"; }

Gate::Gate(GateOptions options) : options_(std::move(options)) {}

Decision Gate::decide(const portus::RequestContext& request, Scope scope) const {
    const bool reading = is_reading(request.method);
    const bool needs_user = scope == Scope::Personal ||
                            (reading && std::ranges::contains(kPersonalReads, request.path));
    std::optional<SessionUser> user;
    if (needs_user && options_.find_user) {
        const auto cookie = portus::get_cookie(request.headers, kSessionCookie);
        if (cookie && !cookie->empty()) {
            user = options_.find_user(*cookie);
            // 切れたログインを、名無しの人として扱わない
            if (!user) return refuse("ログインをやり直してください");
        }
    }
    Decision decision = !reading && scope != Scope::Site
                            ? decide_personal_write(request, scope, user.has_value())
                            : decide_site(request, reading);
    if (decision.is_allowed) decision.user = std::move(user);
    return decision;
}

Decision Gate::decide_site(const portus::RequestContext& request, bool reading) const {
    const std::string read_only = "この Tendentia は閲覧専用です (変更は本社の Tendentia で)";
    if (is_same_machine(request, options_.machine_names())) {
        if (options_.is_read_only && !reading) return refuse(read_only);
        return allow(!options_.is_read_only);
    }
    if (!matches_host(request.headers.get("host"), options_.entrance.hosts))
        return refuse(kUnknownEntrance);
    if (!options_.verifier) {
        return reading ? allow(false)
                       : refuse("公開 URL からは閲覧だけできます (変更はこの端末から)");
    }
    if (!options_.verifier->verify(request.headers.get("cf-access-jwt-assertion")))
        return refuse("Cloudflare Access のログインが必要です");
    const std::string origin = request.headers.combined("origin").value_or("");
    if (!reading && !origin.empty() && origin != options_.entrance.origin)
        return refuse(kOtherSite);
    if (options_.is_read_only && !reading) return refuse(read_only);
    return allow(!options_.is_read_only);
}

bool Gate::is_public_host(const portus::RequestContext& request) const {
    return matches_host(request.headers.get("host"), options_.entrance.hosts);
}

bool Gate::is_from_own_page(const portus::RequestContext& request) const {
    return options_.entrance.origin &&
           request.headers.combined("origin").value_or("") == *options_.entrance.origin;
}

Decision Gate::decide_personal_write(const portus::RequestContext& request, Scope scope,
                                     bool is_logged_in) const {
    const bool is_public = is_public_host(request);
    if ((options_.is_read_only || scope == Scope::Session || is_logged_in) &&
        (!is_public || !is_from_own_page(request) || !is_json(request))) {
        return refuse("同じサイトの JSON 要求だけを受け付けます");
    }
    if (is_same_machine(request, options_.machine_names())) {
        if (!options_.is_read_only) return allow(true);
        return scope == Scope::Session || is_logged_in ? allow(false) : refuse(kLoginToRecord);
    }
    if (!is_public) return refuse(kUnknownEntrance);
    // cookie の付く書き込みなので、別のサイトから送らせる要求と、Origin の無い要求を断る
    if (!is_from_own_page(request)) return refuse(kOtherSite);
    if (scope == Scope::Personal && !is_logged_in) return refuse(kLoginToRecord);
    return allow(false);
}

} // namespace tendentia::access
