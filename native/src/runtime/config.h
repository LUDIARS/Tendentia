// Domain: service-runtime
#pragma once
// 起動の設定。環境変数だけから読む。ポート番号の正本は excubitor.catalog.yaml
// で、ここに既定値は持たない
#include "support/environment.h"
#include "support/expected.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace tendentia::runtime {

// Collector = 巡回して集める (本社)。Viewer = 本社から写して見せるだけ (AWS。巡回も変更もしない)
enum class Role : std::uint8_t { Collector, Viewer };

[[nodiscard]] std::string_view role_name(Role role);

struct RuntimeConfig {
    Role role = Role::Collector;
    std::optional<std::string>
        upstream_url; // Viewer が写しを取りに行く Collector の https の Origin
    std::string host = "127.0.0.1";
    int port = 0;
    std::filesystem::path data_dir;
    std::filesystem::path web_dir; // 画面のファイル
};

// データの置き場所。未設定なら root_dir/data
[[nodiscard]] std::filesystem::path read_data_dir(const support::EnvironmentLookup& environment,
                                                  const std::filesystem::path& root_dir);

// root_dir は、相対の TENDENTIA_DATA_DIR の起点 (Excubitor が渡す作業ディレクトリ = リポの直下)
[[nodiscard]] support::Expected<RuntimeConfig> read_runtime_config(
    const support::EnvironmentLookup& environment, const std::filesystem::path& root_dir);

} // namespace tendentia::runtime
