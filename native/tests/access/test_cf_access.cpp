// Domain: service-runtime
#include "access/cf_access.h"
#include "access/gate.h"
#include "access/rsa_signature.h"
#include "testing.h"

#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <portus/crypto.hpp>
#include <portus/json.hpp>

#include <chrono>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tendentia::access;
using portus::Json;
using tendentia::support::UtcTime;

const std::string kAudience(64, 'a');
constexpr const char* kIssuer = "https://team.cloudflareaccess.com";
constexpr UtcTime kNow = std::chrono::sys_days{std::chrono::year{2026} / 10 / 14};

std::int64_t seconds_from_now(int offset) {
    return std::chrono::floor<std::chrono::seconds>(kNow).time_since_epoch().count() + offset;
}

// テストのたびに作る署名鍵
class TeamKey {
public:
    TeamKey() : key_(EVP_RSA_gen(2048), EVP_PKEY_free) {}

    [[nodiscard]] Json jwk(const std::string& id) const {
        return Json::object({{"kid", id},
                             {"kty", "RSA"},
                             {"n", number(OSSL_PKEY_PARAM_RSA_N)},
                             {"e", number(OSSL_PKEY_PARAM_RSA_E)}});
    }
    [[nodiscard]] std::string token(const Json& claims, const std::string& id = "k1",
                                    const std::string& algorithm = "RS256") const {
        const std::string head =
            portus::base64url_encode(Json::object({{"alg", algorithm}, {"kid", id}}).dump()) + "." +
            portus::base64url_encode(claims.dump());
        const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(),
                                                                              EVP_MD_CTX_free);
        std::vector<unsigned char> signature(
            static_cast<std::size_t>(EVP_PKEY_get_size(key_.get())));
        const std::vector<unsigned char> message(head.begin(), head.end());
        std::size_t length = signature.size();
        const bool is_signed =
            EVP_DigestSignInit(context.get(), nullptr, EVP_sha256(), nullptr, key_.get()) == 1 &&
            EVP_DigestSign(context.get(), signature.data(), &length, message.data(),
                           message.size()) == 1;
        TENDENTIA_CHECK(is_signed);
        return head + "." +
               portus::base64url_encode(std::string(signature.begin(), signature.end()));
    }

private:
    [[nodiscard]] std::string number(const char* name) const {
        BIGNUM* value = nullptr;
        TENDENTIA_CHECK(EVP_PKEY_get_bn_param(key_.get(), name, &value) == 1);
        const std::unique_ptr<BIGNUM, decltype(&BN_free)> owned(value, BN_free);
        std::vector<unsigned char> bytes(static_cast<std::size_t>(BN_num_bytes(value)));
        BN_bn2bin(value, bytes.data());
        return portus::base64url_encode(std::string(bytes.begin(), bytes.end()));
    }

    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key_;
};

const TeamKey& team_key() {
    static const TeamKey key;
    return key;
}

Json valid_claims() {
    return Json::object({{"iss", kIssuer},
                         {"aud", Json::array({kAudience})},
                         {"exp", seconds_from_now(600)},
                         {"email", "neco@example.com"}});
}

Json with(const char* name, Json value) {
    Json claims = valid_claims();
    claims.set(name, std::move(value));
    return claims;
}

std::string tampered(std::string token, std::size_t from_end) {
    char& letter = token[token.size() - from_end];
    letter = letter == 'A' ? 'B' : 'A';
    return token;
}

CfAccessConfig config() { return {.issuer = kIssuer, .audience = kAudience}; }

tendentia::support::EnvironmentLookup environment(
    std::vector<std::pair<std::string, std::string>> values) {
    return [values = std::move(values)](const std::string& name) -> std::optional<std::string> {
        for (const auto& [key, value] : values)
            if (key == name) return value;
        return std::nullopt;
    };
}

} // namespace

TENDENTIA_TEST("Access の設定: 2 つそろえば読み、片方だけや形の違うものは断る") {
    const auto read = [](std::vector<std::pair<std::string, std::string>> values) {
        return read_cf_access_config(environment(std::move(values)));
    };
    const std::string upper(64, 'A');
    TENDENTIA_CHECK(read({}) && !*read({}));
    const auto explicit_pair =
        read({{"TENDENTIA_CF_ACCESS_TEAM_DOMAIN", "https://Team.cloudflareaccess.com/"},
              {"TENDENTIA_CF_ACCESS_AUD", upper}});
    TENDENTIA_CHECK(explicit_pair && *explicit_pair == config());
    const std::string shared =
        Json::object(
            {{"cloudflareAccess", Json::object({{"teamDomain", "team.cloudflareaccess.com"},
                                                {"audience", kAudience}})}})
            .dump();
    const auto from_service = read({{"EXCUBITOR_SERVICE_CONFIG_JSON", shared}});
    TENDENTIA_CHECK(from_service && *from_service == config());
    const auto unrelated = read({{"EXCUBITOR_SERVICE_CONFIG_JSON", R"({"other":1})"}});
    TENDENTIA_CHECK(unrelated && !*unrelated);

    TENDENTIA_CHECK(!read({{"TENDENTIA_CF_ACCESS_AUD", kAudience}}));
    TENDENTIA_CHECK(!read({{"EXCUBITOR_SERVICE_CONFIG_JSON", "{"}}));
    TENDENTIA_CHECK(!read({{"EXCUBITOR_SERVICE_CONFIG_JSON", R"({"cloudflareAccess":1})"}}));
    for (const char* team : {"evil.example.com", "-a.cloudflareaccess.com", ".cloudflareaccess.com",
                             "a.b.cloudflareaccess.com", "http://team.cloudflareaccess.com"}) {
        TENDENTIA_CHECK(!read(
            {{"TENDENTIA_CF_ACCESS_TEAM_DOMAIN", team}, {"TENDENTIA_CF_ACCESS_AUD", kAudience}}));
    }
    TENDENTIA_CHECK(!read({{"TENDENTIA_CF_ACCESS_TEAM_DOMAIN", "team.cloudflareaccess.com"},
                           {"TENDENTIA_CF_ACCESS_AUD", "short"}}));
}

TENDENTIA_TEST("Access の JWT: 正しい署名・発行元・宛先・期限のものだけ通す") {
    CfAccessVerifier verifier(
        config(),
        [](const std::string& url) {
            TENDENTIA_CHECK_TEXT(url, std::string(kIssuer) + "/cdn-cgi/access/certs");
            return std::optional(Json::object({{"keys", Json::array({team_key().jwk("k1")})}}));
        },
        [] { return kNow; });
    const auto accepts = [&](const Json& claims) {
        return verifier.verify(team_key().token(claims)).has_value();
    };
    const auto identity = verifier.verify(team_key().token(valid_claims()));
    TENDENTIA_CHECK(identity && identity->email == "neco@example.com");
    TENDENTIA_CHECK(accepts(with("aud", kAudience)));
    TENDENTIA_CHECK(accepts(with("nbf", seconds_from_now(0))));
    TENDENTIA_CHECK(!accepts(with("aud", Json::array({std::string(64, 'b')}))));
    TENDENTIA_CHECK(!accepts(with("iss", "https://evil.cloudflareaccess.com")));
    TENDENTIA_CHECK(!accepts(with("exp", seconds_from_now(0))));
    TENDENTIA_CHECK(!accepts(with("exp", "9999999999")));
    TENDENTIA_CHECK(!accepts(with("nbf", seconds_from_now(1))));

    const std::string token = team_key().token(valid_claims());
    TENDENTIA_CHECK(!verifier.verify(tampered(token, 20)));  // 署名
    TENDENTIA_CHECK(!verifier.verify(tampered(token, 360))); // 中身
    TENDENTIA_CHECK(!verifier.verify(team_key().token(valid_claims(), "unknown")));
    TENDENTIA_CHECK(!verifier.verify(team_key().token(valid_claims(), "k1", "none")));
    TENDENTIA_CHECK(!verifier.verify(TeamKey().token(valid_claims())));
    for (const char* broken : {"", ".", "a.b.c", "a.b", "a.b.c.d"})
        TENDENTIA_CHECK(!verifier.verify(broken));
    TENDENTIA_CHECK(!verifier.verify(std::string(9000, 'a')));
}

TENDENTIA_TEST("Access の鍵: 覚えて使い、知らない鍵は 60 秒おき、10 分で取り直す") {
    UtcTime now = kNow;
    int fetched = 0;
    std::string id = "k1";
    bool is_reachable = true;
    CfAccessVerifier verifier(
        config(),
        [&](const std::string&) -> std::optional<Json> {
            ++fetched;
            if (!is_reachable) return std::nullopt;
            return Json::object(
                {{"keys", Json::array({Json(), Json::object({{"kid", "ec"}, {"kty", "EC"}}),
                                       team_key().jwk(id)})}});
        },
        [&] { return now; });
    const auto passes = [&](const std::string& key_id) {
        return verifier.verify(team_key().token(with("exp", seconds_from_now(3600)), key_id))
            .has_value();
    };
    TENDENTIA_CHECK(passes("k1") && passes("k1") && fetched == 1);
    id = "k2";
    TENDENTIA_CHECK(!passes("k2") && fetched == 1);
    now += std::chrono::seconds(61);
    TENDENTIA_CHECK(passes("k2") && fetched == 2);
    is_reachable = false;
    now += std::chrono::minutes(9);
    TENDENTIA_CHECK(passes("k2") && fetched == 2);
    now += std::chrono::seconds(61); // 取り直せなくても、前の鍵で続ける
    TENDENTIA_CHECK(passes("k2") && fetched == 3);
}

TENDENTIA_TEST("Access のある入口: 公開の URL は JWT が要り、変更は自分の Origin からだけ") {
    GateOptions options;
    options.entrance = {.origin = "https://tendentia.example.com",
                        .hosts = {"tendentia.example.com"}};
    options.verifier = std::make_shared<CfAccessVerifier>(
        config(),
        [](const std::string&) {
            return std::optional(Json::object({{"keys", Json::array({team_key().jwk("k1")})}}));
        },
        [] { return kNow; });
    options.machine_names = [] { return MachineNames(); };
    const Gate gate(std::move(options));
    const auto decide = [&](const std::string& method, const std::string& origin, bool has_token) {
        portus::RequestContext request;
        request.method = method;
        request.path = "/api/trend-crawler/config";
        request.remote_addr = "192.0.2.9";
        request.headers.add("host", "tendentia.example.com");
        if (!origin.empty()) request.headers.add("origin", origin);
        if (has_token)
            request.headers.add("cf-access-jwt-assertion", team_key().token(valid_claims()));
        const Decision decision = gate.decide(request);
        return decision.is_allowed ? std::string(decision.can_edit ? "edit" : "view")
                                   : decision.reason;
    };
    TENDENTIA_CHECK_TEXT(decide("GET", "", true), "edit");
    TENDENTIA_CHECK_TEXT(decide("PUT", "https://tendentia.example.com", true), "edit");
    TENDENTIA_CHECK_TEXT(decide("GET", "", false), "Cloudflare Access のログインが必要です");
    TENDENTIA_CHECK_TEXT(decide("PUT", "https://evil.com", true),
                         "別のサイトからの要求は受け付けません");
}
