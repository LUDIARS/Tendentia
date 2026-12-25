// Domain: service-runtime
#pragma once
// Cloudflare Access の JWT (Cf-Access-Jwt-Assertion) を、チームが公開している署名鍵で確かめる
#include "support/environment.h"
#include "support/expected.h"
#include "support/utc_time.h"

#include <portus/json.hpp>

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

// NOLINTNEXTLINE(readability-identifier-naming): OpenSSL が決めた名前 (§C9.4)
using EVP_PKEY = struct evp_pkey_st;

namespace tendentia::access {

struct CfAccessConfig {
    std::string issuer;   // "https://<team>.cloudflareaccess.com"
    std::string audience; // Access application の AUD

    bool operator==(const CfAccessConfig&) const = default;
};

// TENDENTIA_CF_ACCESS_* の 2 つ組か、Excubitor の EXCUBITOR_SERVICE_CONFIG_JSON から読む。
//   どちらも無ければ nullopt。片方だけ、形が違うときは失敗 (黙って公開しない)
[[nodiscard]] support::Expected<std::optional<CfAccessConfig>> read_cf_access_config(
    const support::EnvironmentLookup& environment);

struct CfIdentity {
    std::optional<std::string> email;
};

// 鍵の一覧を取る。取れなければ nullopt
using KeyFetcher = std::function<std::optional<portus::Json>(const std::string& url)>;
[[nodiscard]] std::optional<portus::Json> fetch_access_keys(const std::string& url);

// Thread-safety: thread-safe
class CfAccessVerifier {
public:
    explicit CfAccessVerifier(CfAccessConfig config, KeyFetcher fetch = fetch_access_keys,
                              std::function<support::UtcTime()> clock = support::current_time);

    // 正しくない、期限切れ、別のアプリ向けの JWT は nullopt。鍵を取りに行くので、待つことがある
    [[nodiscard]] std::optional<CfIdentity> verify(std::string_view assertion);

private:
    using PublicKey = std::shared_ptr<EVP_PKEY>;

    [[nodiscard]] PublicKey key_for(const std::string& id);
    void refresh_keys(); // mutex_ を持って呼ぶ

    CfAccessConfig config_;
    KeyFetcher fetch_;
    std::function<support::UtcTime()> clock_;
    std::mutex mutex_;
    std::map<std::string, PublicKey> keys_;
    std::optional<support::UtcTime> fetched_at_;
};

} // namespace tendentia::access
