// Domain: service-runtime
#pragma once
#include "support/environment.h"
#include "support/expected.h"

#include <optional>
#include <string>
#include <string_view>

namespace tendentia::login {

inline constexpr std::string_view kProjectKey = "tendentia";

struct LoginConfig {
    std::string cernere_url;        // このサービスから届く Cernere。https か、この端末の http
    std::string cernere_public_url; // ブラウザが開く Cernere
    std::string client_id;
    std::string client_secret;
};

// 4 つとも無ければ nullopt (ログインなし)。一部だけ、形が違うときは失敗にして起動を止める
[[nodiscard]] support::Expected<std::optional<LoginConfig>> read_login_config(
    const support::EnvironmentLookup& environment);

} // namespace tendentia::login
