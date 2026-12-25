// Domain: trend-crawler
#pragma once
// collector 側: viewer
// が持っている位置より後の取得と、巡回と興味の設定を書き出す。開いた記録は出さない
//   1 回の巡回は全部のソースが同じ時刻になるので、位置には時刻でなく id を使う
#include <lapilli/sqlite.hpp>

#include <portus/json.hpp>

#include <array>
#include <cstdint>
#include <string_view>

namespace tendentia::replica {

inline constexpr int kExportLimit = 200;
inline constexpr std::array<std::string_view, 2> kSharedSettings{"trend_crawler.config",
                                                                 "trend_crawler.interest"};

[[nodiscard]] portus::Json export_since(lapilli::sqlite::Database& database,
                                        std::int64_t after_snapshot, int limit = kExportLimit);

} // namespace tendentia::replica
