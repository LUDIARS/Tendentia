// Domain: trend-crawler
#pragma once
// 巡回の設定。JSON の形と、間違いの一覧は Node 版 (zod) と同じ
#include "trend/types.h"

#include <portus/json.hpp>
#include <portus/web/text/shape_check.hpp>

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace tendentia::trend {

inline constexpr std::size_t kMaxSources = 150;
inline constexpr int kMaxItemsPerSource = 50;

struct CrawlerConfig {
    int defaults_version = 0;
    bool is_enabled = true;
    int interval_hours = 3;
    int items_per_source = 20;
    int retention_days = 30; // これより古い取得は、巡回のたびに消す
    std::vector<Source> sources;

    bool operator==(const CrawlerConfig&) const = default;
};

[[nodiscard]] CrawlerConfig default_crawler_config();
// 違えば nullopt。間違いは check に入る
[[nodiscard]] std::optional<CrawlerConfig> read_crawler_config(
    const portus::Json& written, portus::web::js::ShapeChecker& check);
[[nodiscard]] portus::Json to_json(const CrawlerConfig& config);

// 設定を保存したあとで既定に加わった取得先を足す。利用者が消した古い既定は戻さない
[[nodiscard]] CrawlerConfig with_new_default_sources(CrawlerConfig config);
[[nodiscard]] const Source* find_source(const CrawlerConfig& config, std::string_view id);

} // namespace tendentia::trend
