// Domain: service-runtime
#include "app/session_api.h"

#include "app/reply.h"
#include "support/utc_time.h"

#include <portus/http_cookie.hpp>
#include <portus/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace tendentia::app {
namespace {

using portus::Json;
using portus::Reply;
using portus::RequestContext;

constexpr std::string_view kNonceCookie = "td_login_nonce";
constexpr const char* kNoncePath = "/api/session";
constexpr std::chrono::minutes kNonceLifetime{5};
constexpr int kBadRequest = 400;
constexpr int kForbidden = 403;
constexpr int kNotFound = 404;
constexpr int kPayloadTooLarge = 413;
constexpr int kUnavailable = 503;

std::string cookie_of(const RequestContext& request, std::string_view name) {
    return portus::get_cookie(request.headers, name).value_or("");
}

Json written_json(const RequestContext& request) {
    try {
        return Json::parse(request.body);
    } catch (const portus::JsonError&) {
        return {};
    }
}

portus::SetCookieOptions cookie_options(std::string path) {
    portus::SetCookieOptions options;
    options.path = std::move(path);
    options.secure = true;
    return options;
}

void set_cookie(Reply& reply, std::string_view name, const std::string& value, std::string path,
                std::chrono::milliseconds lifetime) {
    portus::SetCookieOptions options = cookie_options(std::move(path));
    options.http_only = true;
    options.same_site = portus::CookieSameSite::strict;
    options.max_age =
        std::max(std::chrono::floor<std::chrono::seconds>(lifetime), std::chrono::seconds(0))
            .count();
    reply.headers.emplace_back("set-cookie", portus::set_cookie_header(name, value, options));
}

void delete_nonce_cookie(Reply& reply) {
    reply.headers.emplace_back(
        "set-cookie", portus::delete_cookie_header(kNonceCookie, cookie_options(kNoncePath)));
}

void delete_session_cookie(Reply& reply) {
    reply.headers.emplace_back(
        "set-cookie", portus::delete_cookie_header(access::kSessionCookie, cookie_options("/")));
}

// PKCE の verifier。/^[A-Za-z0-9._~-]{43,128}$/
bool is_verifier(std::string_view text) {
    constexpr std::size_t kMinLength = 43;
    constexpr std::size_t kMaxLength = 128;
    return text.size() >= kMinLength && text.size() <= kMaxLength &&
           std::ranges::all_of(text, [](char c) {
               return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                      c == '.' || c == '_' || c == '~' || c == '-';
           });
}

login::ServiceOperation operation_of(const RequestContext& request,
                                     const PersonalOperationView& operation) {
    return {.action = std::string(operation.action),
            .resource = "self:" + std::string(operation.path),
            .risk = access::is_reading(request.method) ? login::OperationRisk::SensitiveRead
                                                       : login::OperationRisk::Important,
            .body = request.body};
}

class SessionApi {
public:
    SessionApi(const access::Gate& gate, login::LoginService* service)
        : gate_(gate), service_(service) {}

    using Method = Reply (SessionApi::*)(RequestContext&) const;
    [[nodiscard]] portus::RouteDef route(const char* http_method, const std::string& path,
                                         Method method) const {
        constexpr std::size_t kMaxBodyBytes = std::size_t{16} * 1024;
        portus::RouteDef route(http_method, path, [api = *this, method](RequestContext& request) {
            Reply reply = (api.*method)(request);
            reply.headers.emplace_back("cache-control", "no-store");
            return reply;
        });
        route.without_body_merge().with_body_limit(kMaxBodyBytes, [](const portus::RequestHead&) {
            return text_reply(kPayloadTooLarge, "Payload Too Large");
        });
        return route;
    }
    template <Method Action>
    Reply guarded(RequestContext& request) const {
        const access::Decision decision = gate_.decide(request, access::Scope::Session);
        return decision.is_allowed ? (this->*Action)(request)
                                   : error_reply(kForbidden, decision.reason);
    }

    Reply get_session(RequestContext& request) const;
    Reply log_out(RequestContext& request) const;
    Reply cancel_login(RequestContext& request) const;
    Reply start_login(RequestContext& request) const;
    Reply complete_login(RequestContext& request) const;
    Reply no_such_route(RequestContext& /*request*/) const {
        return text_reply(kNotFound, "404 Not Found");
    }

private:
    [[nodiscard]] Reply exchange(const RequestContext& request, const Json& written,
                                 const std::string& owner) const;

    const access::Gate& gate_;
    login::LoginService* service_;
};

Reply SessionApi::get_session(RequestContext& request) const {
    Json session = Json::object(
        {{"loginAvailable", service_ != nullptr},
         {"cernereUrl", service_ == nullptr ? Json() : Json(service_->config.cernere_public_url)},
         {"user", Json()}});
    const SessionState state = current_session(request, service_);
    switch (state.status) {
        case SessionStatus::Anonymous: break;
        case SessionStatus::Expired:
            // cookie を持って来た人を、名無しの人として扱わない
            session.set("error", "ログインをやり直してください");
            return json_reply(session, kForbidden);
        case SessionStatus::Unconfirmed:
            return error_reply(kUnavailable, "ログインを確認できません");
        case SessionStatus::Active:
            session.set("user",
                        Json::object({{"displayName", state.user->display_name.value_or("")}}));
    }
    return json_reply(session);
}

Reply SessionApi::log_out(RequestContext& request) const {
    bool is_revoked = true;
    if (service_ != nullptr) {
        service_->pending.cancel(cookie_of(request, kNonceCookie));
        is_revoked = service_->sessions.revoke(cookie_of(request, access::kSessionCookie));
    }
    Reply reply =
        is_revoked
            ? json_reply(Json::object({{"ok", true}}))
            : error_reply(kUnavailable, "ログアウトしました。Cernere の失効確認はできませんでした");
    delete_nonce_cookie(reply);
    delete_session_cookie(reply);
    return reply;
}

// 応答を受け取れなかった画面が、出来上がったかもしれないログインも含めて取り消す
Reply SessionApi::cancel_login(RequestContext& request) const {
    const std::string nonce = written_json(request).at("nonce").as_string();
    if (!login::is_token_shape(nonce)) return error_reply(kBadRequest, "不正な中断要求です");
    if (service_ != nullptr) service_->pending.cancel_nonce(nonce);
    return json_reply(Json::object({{"ok", true}}));
}

Reply SessionApi::start_login(RequestContext& request) const {
    if (service_ == nullptr) return error_reply(kNotFound, "この Tendentia ではログインできません");
    const Json written = written_json(request);
    const std::string& challenge = written.at("challenge").as_string();
    const std::string& state = written.at("state").as_string();
    if (!login::is_token_shape(challenge) || !login::is_token_shape(state))
        return error_reply(kBadRequest, "PKCE が必要です");
    const auto attempt =
        service_->pending.start(cookie_of(request, kNonceCookie), challenge, state);
    if (!attempt) return error_reply(kUnavailable, "ログインが混み合っています");
    // 新しい交換の前に、前のログインを終わらせる
    if (!service_->sessions.revoke(cookie_of(request, access::kSessionCookie))) {
        service_->pending.cancel(attempt->owner);
        return error_reply(kUnavailable, "Cernere の失効確認ができません");
    }
    Reply reply = json_reply(
        Json::object({{"nonce", attempt->nonce}, {"clientId", service_->config.client_id}}));
    delete_session_cookie(reply);
    set_cookie(reply, kNonceCookie, attempt->owner, kNoncePath, kNonceLifetime);
    return reply;
}

Reply SessionApi::complete_login(RequestContext& request) const {
    constexpr std::size_t kMaxCodeLength = 2048;
    if (service_ == nullptr) return error_reply(kNotFound, "この Tendentia ではログインできません");
    const Json written = written_json(request);
    const std::string owner = cookie_of(request, kNonceCookie);
    const std::string& code = written.at("code").as_string();
    if (code.empty() || code.size() > kMaxCodeLength || !written.at("nonce").is_string() ||
        !written.at("state").is_string() || !is_verifier(written.at("verifier").as_string())) {
        service_->pending.cancel(owner);
        return error_reply(kBadRequest, "ログインの応答が不正です");
    }
    return exchange(request, written, owner);
}

Reply SessionApi::exchange(const RequestContext& request, const Json& written,
                           const std::string& owner) const {
    login::PendingLogins& pending = service_->pending;
    login::Sessions& sessions = service_->sessions;
    const std::string& verifier = written.at("verifier").as_string();
    const auto attempt = pending.take(owner, written.at("nonce").as_string(),
                                      written.at("state").as_string(), verifier);
    if (!attempt) return error_reply(kForbidden, "ログインをやり直してください");

    const std::string session = login::random_token();
    const support::Expected<login::ServiceGrant> grant =
        service_->client.log_in(written.at("code").as_string(), verifier, session);
    // 交換の間に取り消されていたら、使わずに失効を頼む
    const bool is_complete = grant && pending.is_current(owner, attempt) &&
                             sessions.add(*grant, session) &&
                             pending.finish(owner, attempt, [&sessions, session] {
                                 (void)sessions.revoke(session); // こちらでは、もう終わっている
                             });
    if (!is_complete) {
        if (!grant) request.log.warn("login failed: " + grant.error().message);
        pending.cancel(owner);
        if (grant) (void)service_->client.revoke(*grant); // 頼めなくても、短い期限で切れる
        Reply reply = error_reply(kUnavailable, "ログインを確認できません。もう一度お試しください");
        delete_nonce_cookie(reply);
        return reply;
    }
    Reply reply = json_reply(
        Json::object({{"user", Json::object({{"displayName", grant->user.display_name}})}}));
    set_cookie(reply, access::kSessionCookie, session, "/",
               grant->expires_at - support::current_time());
    delete_nonce_cookie(reply);
    return reply;
}

} // namespace

SessionState current_session(const RequestContext& request, login::LoginService* service) {
    const std::string cookie = cookie_of(request, access::kSessionCookie);
    if (cookie.empty()) return {};
    std::optional<access::SessionUser> user =
        service == nullptr ? std::nullopt : service->sessions.check(cookie);
    if (!user) return {.status = SessionStatus::Expired, .user = std::nullopt};
    const bool is_confirmed = service->sessions.run(
        cookie, user->user_id,
        operation_of(request, {.action = "tendentia.personal.session", .path = "/api/session"}),
        [] {});
    if (!is_confirmed) return {.status = SessionStatus::Unconfirmed, .user = std::nullopt};
    return {.status = SessionStatus::Active, .user = std::move(user)};
}

std::vector<portus::RouteDef> session_routes(const access::Gate& gate,
                                             login::LoginService* service) {
    const SessionApi api(gate, service);
    const std::string base = "/api/session";
    return {
        api.route("GET", base, &SessionApi::get_session),
        api.route("POST", base + "/logout", &SessionApi::guarded<&SessionApi::log_out>),
        api.route("POST", base + "/login/cancel", &SessionApi::guarded<&SessionApi::cancel_login>),
        api.route("POST", base + "/login/start", &SessionApi::guarded<&SessionApi::start_login>),
        api.route("POST", base + "/login/complete",
                  &SessionApi::guarded<&SessionApi::complete_login>),
        api.route("POST", base + "/{rest:*}", &SessionApi::guarded<&SessionApi::no_such_route>),
    };
}

PersonalRunner personal_runner(login::LoginService& service) {
    return [&service](const RequestContext& request, const access::SessionUser& user,
                      const PersonalOperationView& operation,
                      const std::function<Reply()>& execute) -> support::Expected<Reply> {
        std::optional<Reply> reply;
        const bool is_executed =
            service.sessions.run(cookie_of(request, access::kSessionCookie), user.user_id,
                                 operation_of(request, operation), [&] { reply = execute(); });
        if (!is_executed || !reply) return support::failure("本人の操作を確認できません");
        return *std::move(reply);
    };
}

} // namespace tendentia::app
