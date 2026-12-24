// Domain: service-runtime
#include "login/cernere_client.h"

#include <portus/crypto.hpp>
#include <portus/id.hpp>
#include <portus/net.hpp>

#include <algorithm>
#include <chrono>
#include <optional>
#include <string_view>
#include <utility>

namespace tendentia::login {
namespace {

using portus::Json;

constexpr int kExchangeTimeoutMs = 15'000;
constexpr int kAuthorityTimeoutMs = 10'000;
constexpr int kUnauthorized = 401;
constexpr std::chrono::minutes kLongestSession{15};

struct Answer {
    int status = 0;
    std::string body;
};

// 送れなかったときは、理由を失敗として返す。リダイレクトには従わない
support::Expected<Answer> post(const std::string& url, const Json& body, const std::string& bearer,
                               int timeout_ms, portus::FetchCancelFlag cancel) {
    portus::FetchRequest request;
    request.method = "POST";
    request.headers = {{"content-type", "application/json"}};
    if (!bearer.empty()) request.headers.emplace_back("authorization", "Bearer " + bearer);
    request.body = body.dump();
    request.timeout_ms = timeout_ms;
    request.cancel = std::move(cancel);
    try {
        portus::FetchResponse response = portus::fetch(url, request);
        return Answer{.status = response.status, .body = std::move(response.body)};
    } catch (const portus::FetchError& error) {
        return support::failure(std::string("Cernere に届きません: ") + error.what());
    }
}

support::Expected<Json> read_answer(const Answer& answer) {
    constexpr int kFirstSuccess = 200;
    constexpr int kFirstRedirect = 300;
    if (answer.status < kFirstSuccess || answer.status >= kFirstRedirect)
        return support::failure("Cernere が HTTP " + std::to_string(answer.status) +
                                " を返しました");
    try {
        return Json::parse(answer.body);
    } catch (const portus::JsonError&) {
        return support::failure("Cernere の応答が JSON ではありません");
    }
}

std::optional<CernereUser> read_user(const Json& user) {
    const bool is_valid = user.at("id").is_string() && user.at("role").is_string() &&
                          user.at("displayName").is_string() &&
                          (user.at("email").is_null() || user.at("email").is_string());
    if (!is_valid) return std::nullopt;
    return CernereUser{.id = user.at("id").as_string(),
                       .display_name = user.at("displayName").as_string(),
                       .role = user.at("role").as_string()};
}

// bind と check の応答。期限の切れたものは受け付けない
support::Expected<ServiceGrant> read_grant(const Json& answer, std::string project_token,
                                           std::string session_binding) {
    std::optional<CernereUser> user = read_user(answer.at("user"));
    const std::optional<support::UtcTime> expires_at =
        support::time_from_iso(answer.at("expiresAt").as_string());
    if (!user || !answer.at("projectKey").is_string() || !expires_at ||
        *expires_at <= support::current_time()) {
        return support::failure("Cernere の応答の形が不正です");
    }
    return ServiceGrant{.project_token = std::move(project_token),
                        .session_binding = std::move(session_binding),
                        .project_key = answer.at("projectKey").as_string(),
                        .user = *std::move(user),
                        .expires_at = *expires_at};
}

Json credentials_of(const ServiceGrant& grant) {
    return Json::object(
        {{"projectToken", grant.project_token}, {"sessionBinding", grant.session_binding}});
}

bool is_alive(const ServiceGrant& grant) { return grant.expires_at > support::current_time(); }

std::string_view risk_name(OperationRisk risk) {
    return risk == OperationRisk::Important ? "important" : "sensitive_read";
}

} // namespace

std::string sha256_base64url(std::string_view text) {
    return portus::base64url_encode(portus::sha256(text));
}

std::string random_token() {
    constexpr std::size_t kBytes = 32;
    return portus::base64url_encode(portus::random_bytes(kBytes));
}

bool is_token_shape(std::string_view text) {
    constexpr std::size_t kLength = 43;
    return text.size() == kLength && std::ranges::all_of(text, [](char c) {
               return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                      c == '_' || c == '-';
           });
}

CernereClient::CernereClient(LoginConfig config) : config_(std::move(config)) {}

void CernereClient::stop() { cancel_->store(true); }

support::Expected<ServiceGrant> CernereClient::log_in(const std::string& code,
                                                      const std::string& verifier,
                                                      const std::string& session) {
    const support::Expected<Json> exchanged =
        call("/api/auth/exchange", Json::object({{"code", code}, {"code_verifier", verifier}}),
             kExchangeTimeoutMs);
    if (!exchanged) return support::Unexpected(exchanged.error());
    const std::optional<CernereUser> user = read_user(exchanged->at("user"));
    const std::string& project_token = exchanged->at("projectToken").as_string();
    // 広い権限の token が付いて来る応答は、相手が違うとみなして使わない
    if (!user || project_token.empty() || exchanged->find("accessToken") != nullptr ||
        exchanged->find("refreshToken") != nullptr) {
        return support::failure("Cernere の交換の応答の形が不正です");
    }
    support::Expected<ServiceGrant> grant = bind(project_token, session);
    if (grant && (grant->project_key != kProjectKey || grant->user.id != user->id ||
                  grant->expires_at > support::current_time() + kLongestSession)) {
        (void)revoke(*grant); // 確かめられなくても、こちらでは使わない
        return support::failure("ログインの対象が一致しません");
    }
    return grant;
}

support::Expected<ServiceGrant> CernereClient::bind(const std::string& project_token,
                                                    const std::string& session) {
    std::string binding = sha256_base64url(session);
    const support::Expected<Json> bound = call_authority(
        "bind", Json::object({{"projectToken", project_token}, {"sessionBinding", binding}}));
    if (!bound) return support::Unexpected(bound.error());
    return read_grant(*bound, project_token, std::move(binding));
}

support::Expected<ServiceGrant> CernereClient::check(const ServiceGrant& grant) {
    if (!is_alive(grant)) return support::failure("ログインの期限が切れています");
    const support::Expected<Json> answer = call_authority("check", credentials_of(grant));
    if (!answer) return support::Unexpected(answer.error());
    support::Expected<ServiceGrant> checked =
        read_grant(*answer, grant.project_token, grant.session_binding);
    if (checked && (checked->user.id != grant.user.id || checked->user.role != grant.user.role ||
                    checked->project_key != grant.project_key)) {
        return support::failure("ログインした人が変わっています");
    }
    return checked;
}

bool CernereClient::revoke(const ServiceGrant& grant) {
    if (!is_alive(grant)) return false;
    const support::Expected<Json> answer = call_authority("revoke", credentials_of(grant));
    return answer && answer->at("revoked") == Json(true);
}

bool CernereClient::authorize(const ServiceGrant& grant, const ServiceOperation& operation) {
    constexpr int kPermitSeconds = 30;
    if (!is_alive(grant)) return false;
    const Json request_id(portus::uuidv4());
    const Json risk(std::string(risk_name(operation.risk)));
    Json body = credentials_of(grant);
    body.set("action", operation.action);
    body.set("resource", operation.resource);
    body.set("requestId", request_id);
    body.set("contentDigest", sha256_base64url(operation.body));
    const support::Expected<Json> permission = call_authority("authorize", body);
    if (!permission || !is_token_shape(permission->at("permit").as_string()) ||
        permission->at("expiresIn") != Json(kPermitSeconds) || permission->at("risk") != risk) {
        return false;
    }
    body.set("permit", permission->at("permit"));
    const support::Expected<Json> consumed = call_authority("consume", body);
    return consumed && consumed->at("allowed") == Json(true) &&
           consumed->at("requestId") == request_id && consumed->at("risk") == risk;
}

support::Expected<Json> CernereClient::call_authority(const std::string& action, const Json& body) {
    return call("/api/auth/service/" + action, body, kAuthorityTimeoutMs);
}

support::Expected<Json> CernereClient::call(const std::string& path, const Json& body,
                                            int timeout_ms) {
    const support::Expected<std::string> token = credential();
    if (!token) return support::Unexpected(token.error());
    const support::Expected<Answer> answer =
        post(config_.cernere_url + path, body, *token, timeout_ms, cancel_);
    if (!answer) return support::Unexpected(answer.error());
    if (answer->status == kUnauthorized) {
        // 資格が無効になったのかもしれないので、次の要求で取り直す。この要求はやり直さない
        const std::scoped_lock lock(mutex_);
        if (credential_.token == *token) credential_ = {};
    }
    return read_answer(*answer);
}

support::Expected<std::string> CernereClient::credential() {
    const std::scoped_lock lock(mutex_);
    if (credential_.token.empty() || credential_.expires_at <= support::current_time()) {
        support::Expected<Credential> renewed = authenticate_project();
        if (!renewed) return support::Unexpected(renewed.error());
        credential_ = std::move(renewed).value();
    }
    return credential_.token;
}

support::Expected<CernereClient::Credential> CernereClient::authenticate_project() const {
    constexpr double kMarginSeconds = 60;
    constexpr double kLongestSeconds = 366.0 * 24 * 60 * 60;
    const support::Expected<Answer> answer =
        post(config_.cernere_url + "/api/auth/login",
             Json::object({{"grant_type", "project_credentials"},
                           {"client_id", config_.client_id},
                           {"client_secret", config_.client_secret}}),
             {}, kExchangeTimeoutMs, cancel_);
    if (!answer) return support::Unexpected(answer.error());
    const support::Expected<Json> written = read_answer(*answer);
    if (!written) return support::Unexpected(written.error());
    const Json& token = written->at("accessToken");
    const double seconds =
        written->at("expiresIn").is_number() ? written->at("expiresIn").as_number() : 0;
    if (written->at("tokenType") != Json("project") || !token.is_string() ||
        token.as_string().empty() || seconds <= kMarginSeconds || seconds > kLongestSeconds ||
        written->at("project").at("key") != Json(std::string(kProjectKey))) {
        return support::failure("Cernere のサービスの資格の応答の形が不正です");
    }
    const auto lifetime = std::chrono::duration<double>(seconds - kMarginSeconds);
    return Credential{.token = token.as_string(),
                      .expires_at = support::current_time() +
                                    std::chrono::floor<std::chrono::milliseconds>(lifetime)};
}

} // namespace tendentia::login
