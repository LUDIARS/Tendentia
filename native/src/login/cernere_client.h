// Domain: service-runtime
#pragma once
// Cernere (認証のサービス) への要求。ログインの交換、本人の確認と失効、本人の操作 1 回ごとの許可
//   Node 版が固定して使う Composite SDK (vendor/cernere-composite) と同じ要求を送り、同じ所で断る。
//   許可を覚えておくことと、自動のやり直しはしない
#include "login/login_config.h"
#include "support/expected.h"
#include "support/utc_time.h"

#include <portus/json.hpp>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace tendentia::login {

struct CernereUser {
    std::string id;
    std::string display_name;
    std::string role;

    bool operator==(const CernereUser&) const = default;
};

// ログイン 1 回分の権限。ブラウザにもログにも出さない
struct ServiceGrant {
    std::string project_token;
    std::string session_binding; // こちらのセッションの値の SHA-256
    std::string project_key;
    CernereUser user;
    support::UtcTime expires_at;
};

// Cernere に登録した、操作の重さ
enum class OperationRisk : std::uint8_t { SensitiveRead, Important };

struct ServiceOperation {
    std::string action;
    std::string resource;
    OperationRisk risk = OperationRisk::SensitiveRead;
    std::string body; // 受け取った本文そのもの。読み取りなら空
};

// Thread-safety: thread-safe。どれも通信するので、10 秒ほど待つことがある
class CernereClient {
public:
    explicit CernereClient(LoginConfig config);

    // 認可コードを使い、session (こちらで作った乱数) に結び付ける。コードは 1 度しか使えない
    [[nodiscard]] support::Expected<ServiceGrant> log_in(const std::string& code,
                                                         const std::string& verifier,
                                                         const std::string& session);
    // 今も有効なら、新しい期限の付いた権限を返す
    [[nodiscard]] support::Expected<ServiceGrant> check(const ServiceGrant& grant);
    // 失効を確かめられたら true
    [[nodiscard]] bool revoke(const ServiceGrant& grant);
    // 操作 1 回分の許可を取り、使い切る。許されなければ false
    [[nodiscard]] bool authorize(const ServiceGrant& grant, const ServiceOperation& operation);
    // 動いている通信を打ち切り、以後は通信しない
    void stop();

private:
    struct Credential {
        std::string token;
        support::UtcTime expires_at;
    };
    [[nodiscard]] support::Expected<std::string> credential();
    [[nodiscard]] support::Expected<Credential> authenticate_project() const;
    [[nodiscard]] support::Expected<ServiceGrant> bind(const std::string& project_token,
                                                       const std::string& session);
    // このサービスの資格を付けて送る
    [[nodiscard]] support::Expected<portus::Json> call(const std::string& path,
                                                       const portus::Json& body, int timeout_ms);
    [[nodiscard]] support::Expected<portus::Json> call_authority(const std::string& action,
                                                                 const portus::Json& body);

    LoginConfig config_;
    std::shared_ptr<std::atomic<bool>> cancel_ = std::make_shared<std::atomic<bool>>(false);
    std::mutex mutex_; // 資格の取り直しを、同時に 1 つにする
    Credential credential_;
};

[[nodiscard]] std::string sha256_base64url(std::string_view text);
[[nodiscard]] std::string random_token(); // 32 バイトの乱数。base64url で 43 文字
[[nodiscard]] bool is_token_shape(std::string_view text);

} // namespace tendentia::login
