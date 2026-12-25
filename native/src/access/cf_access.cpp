// Domain: service-runtime
#include "access/cf_access.h"

#include "access/rsa_signature.h"

#include <portus/crypto.hpp>
#include <portus/net.hpp>
#include <portus/text.hpp>
#include <portus/util.hpp>

#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>
#include <vector>

namespace tendentia::access {
namespace {

using portus::Json;

struct WrittenConfig {
    std::string team;
    std::string audience;
};

std::string trimmed(const std::optional<std::string>& text) {
    return text ? std::string(portus::ecma_trim(*text)) : std::string();
}

support::Expected<WrittenConfig> read_service_config(const std::string& serialized) {
    if (serialized.empty()) return WrittenConfig{};
    Json config;
    try {
        config = Json::parse(serialized);
    } catch (const portus::JsonError&) {
        return support::failure("EXCUBITOR_SERVICE_CONFIG_JSON が JSON ではありません");
    }
    const Json* access = config.find("cloudflareAccess");
    if (access == nullptr) return WrittenConfig{};
    if (!access->is_object()) return support::failure("cloudflareAccess の形が不正です");
    return WrittenConfig{.team = trimmed(access->at("teamDomain").as_string()),
                         .audience = trimmed(access->at("audience").as_string())};
}

// /^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.cloudflareaccess\.com$/ (小文字にしたあと)
bool is_team_domain(std::string_view host) {
    constexpr std::string_view kDomain = ".cloudflareaccess.com";
    constexpr std::size_t kMaxTeamLength = 63;
    if (!host.ends_with(kDomain)) return false;
    host.remove_suffix(kDomain.size());
    return !host.empty() && host.size() <= kMaxTeamLength && !host.starts_with('-') &&
           !host.ends_with('-') && std::ranges::all_of(host, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
           });
}

bool is_audience(std::string_view tag) {
    constexpr std::size_t kMinLength = 32;
    constexpr std::size_t kMaxLength = 128;
    return tag.size() >= kMinLength && tag.size() <= kMaxLength &&
           std::ranges::all_of(
               tag, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

struct Jwt {
    Json header;
    Json claims;
    std::string signed_part;
    std::string signature;
};

std::optional<Json> decode_part(std::string_view part) {
    try {
        Json value = Json::parse(portus::base64_decode_lenient(part));
        return value.is_object() ? std::optional(std::move(value)) : std::nullopt;
    } catch (const portus::JsonError&) {
        return std::nullopt;
    }
}

// 署名を確かめる前の JWT。中身はまだ信じない
std::optional<Jwt> decode_jwt(std::string_view token) {
    constexpr std::size_t kParts = 3;
    const std::vector<std::string> parts = portus::split(token, '.');
    const bool is_compact =
        parts.size() == kParts && std::ranges::all_of(parts, [](const std::string& part) {
            return !part.empty() && std::ranges::all_of(part, [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                       c == '-' || c == '_';
            });
        });
    if (!is_compact) return std::nullopt;
    std::optional<Json> header = decode_part(parts[0]);
    std::optional<Json> claims = decode_part(parts[1]);
    if (!header || !claims) return std::nullopt;
    return Jwt{.header = *std::move(header),
               .claims = *std::move(claims),
               .signed_part = parts[0] + "." + parts[1],
               .signature = portus::base64_decode_lenient(parts[2])};
}

bool are_claims_accepted(const Json& claims, const CfAccessConfig& config, support::UtcTime now) {
    const auto seconds = static_cast<double>(
        std::chrono::floor<std::chrono::seconds>(now).time_since_epoch().count());
    const Json& audience = claims.at("aud");
    const Json expected(config.audience);
    const bool is_for_us = audience.is_array() ? std::ranges::contains(audience.items(), expected)
                                               : audience == expected;
    const Json* const not_before = claims.find("nbf");
    return claims.at("iss") == Json(config.issuer) && is_for_us && claims.at("exp").is_number() &&
           claims.at("exp").as_number() > seconds &&
           (not_before == nullptr ||
            (not_before->is_number() && not_before->as_number() <= seconds));
}

} // namespace

support::Expected<std::optional<CfAccessConfig>> read_cf_access_config(
    const support::EnvironmentLookup& environment) {
    WrittenConfig written{.team = trimmed(environment("TENDENTIA_CF_ACCESS_TEAM_DOMAIN")),
                          .audience = trimmed(environment("TENDENTIA_CF_ACCESS_AUD"))};
    if (written.team.empty() && written.audience.empty()) {
        support::Expected<WrittenConfig> shared =
            read_service_config(trimmed(environment("EXCUBITOR_SERVICE_CONFIG_JSON")));
        if (!shared) return support::Unexpected(shared.error());
        written = std::move(shared).value();
    }
    if (written.team.empty() && written.audience.empty()) return std::optional<CfAccessConfig>();
    if (written.team.empty() || written.audience.empty()) {
        return support::failure(
            "Cloudflare Access の team domain と AUD は 2 つそろえて設定してください");
    }
    constexpr std::string_view kScheme = "https://";
    std::string team = portus::to_lower(written.team);
    if (team.starts_with(kScheme)) team.erase(0, kScheme.size());
    if (team.ends_with('/')) team.pop_back();
    if (!is_team_domain(team)) {
        return support::failure(
            "Cloudflare Access の team domain は "
            "<team>.cloudflareaccess.com 形式で指定してください");
    }
    std::string audience = portus::to_lower(written.audience);
    if (!is_audience(audience))
        return support::failure("Cloudflare Access の AUD タグの形が不正です");
    return std::optional(
        CfAccessConfig{.issuer = std::string(kScheme) + team, .audience = std::move(audience)});
}

std::optional<Json> fetch_access_keys(const std::string& url) {
    constexpr int kTimeoutMs = 5'000;
    portus::JsonRequest request;
    request.headers = {{"Accept", "application/json"}};
    request.timeout_ms = kTimeoutMs;
    try {
        return portus::fetch_json(url, request);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

CfAccessVerifier::CfAccessVerifier(CfAccessConfig config, KeyFetcher fetch,
                                   std::function<support::UtcTime()> clock)
    : config_(std::move(config)), fetch_(std::move(fetch)), clock_(std::move(clock)) {}

std::optional<CfIdentity> CfAccessVerifier::verify(std::string_view assertion) {
    constexpr std::size_t kMaxAssertionLength = 8192;
    if (assertion.empty() || assertion.size() > kMaxAssertionLength) return std::nullopt;
    const std::optional<Jwt> jwt = decode_jwt(assertion);
    if (!jwt || !jwt->header.at("kid").is_string() || jwt->header.at("alg") != Json("RS256"))
        return std::nullopt;
    const PublicKey key = key_for(jwt->header.at("kid").as_string());
    if (!key || !verify_rs256(*key, jwt->signed_part, jwt->signature) ||
        !are_claims_accepted(jwt->claims, config_, clock_())) {
        return std::nullopt;
    }
    const Json& email = jwt->claims.at("email");
    return CfIdentity{.email = email.is_string() ? std::optional(email.as_string()) : std::nullopt};
}

CfAccessVerifier::PublicKey CfAccessVerifier::key_for(const std::string& id) {
    constexpr std::chrono::minutes kKeyLifetime{10};
    constexpr std::chrono::seconds kUnknownKeyRetry{60};
    const std::scoped_lock lock(mutex_);
    const auto is_older_than = [&](std::chrono::milliseconds age) {
        return !fetched_at_ || clock_() - *fetched_at_ > age;
    };
    if (keys_.empty() || is_older_than(kKeyLifetime)) refresh_keys();
    if (!keys_.contains(id) && is_older_than(kUnknownKeyRetry)) refresh_keys();
    const auto found = keys_.find(id);
    return found == keys_.end() ? nullptr : found->second;
}

void CfAccessVerifier::refresh_keys() {
    const std::optional<Json> body = fetch_(config_.issuer + "/cdn-cgi/access/certs");
    fetched_at_ = clock_();
    if (!body) return; // 取れなければ、前の鍵を使い続ける
    keys_.clear();
    for (const Json& key : body->at("keys").items()) {
        if (!key.at("kid").is_string() || key.at("kty") != Json("RSA")) continue;
        if (PublicKey read = read_rsa_key(key)) keys_.emplace(key.at("kid").as_string(), read);
    }
}

} // namespace tendentia::access
