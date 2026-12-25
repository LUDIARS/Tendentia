// Domain: service-runtime
#pragma once
// 公開の入口。自分の公開 URL と、公開として受け付けるホスト名
#include "support/environment.h"
#include "support/expected.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::access {

struct PublicEntrance {
    std::optional<std::string> origin; // "https://tendentia.example.com"
    std::vector<std::string> hosts;    // 小文字。先頭が点なら、そのドメインと配下の全部
};

// TENDENTIA_SELF_URL と LUDIARS_ALLOWED_HOSTS。形が違えば失敗にして、起動を止める
[[nodiscard]] support::Expected<PublicEntrance> read_public_entrance(
    const support::EnvironmentLookup& environment);

// host は Host ヘッダの値
[[nodiscard]] bool matches_host(std::string_view host, std::span<const std::string> allowed);

} // namespace tendentia::access
