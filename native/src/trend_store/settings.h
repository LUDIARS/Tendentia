// Domain: trend-crawler
#pragma once
// app_settings に置く設定。壊れた巡回の設定は知らせ、壊れた興味の設定は既定として扱う (Node
// 版と同じ)
#include "support/expected.h"
#include "trend/crawler_config.h"
#include "trend/interest.h"

#include <lapilli/sqlite.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace tendentia::trend_store {

inline constexpr std::string_view kConfigKey = "trend_crawler.config";
inline constexpr std::string_view kInterestKey = "trend_crawler.interest";

[[nodiscard]] std::optional<std::string> read_setting(lapilli::sqlite::Database& database,
                                                      std::string_view key);
void write_setting(lapilli::sqlite::Database& database, std::string_view key,
                   std::string_view value);

// 保存が無ければ既定。あとから既定に加わった取得先は、読むときに足す
[[nodiscard]] support::Expected<trend::CrawlerConfig> load_crawler_config(
    lapilli::sqlite::Database& database);
// 保存した形を返す
trend::CrawlerConfig save_crawler_config(lapilli::sqlite::Database& database,
                                         trend::CrawlerConfig config);

// 保存された文字列から読む。壊れていれば nullopt
[[nodiscard]] std::optional<trend::InterestPrefs> parse_interest_prefs(std::string_view text);
[[nodiscard]] trend::InterestPrefs load_interest_prefs(lapilli::sqlite::Database& database);
trend::InterestPrefs save_interest_prefs(lapilli::sqlite::Database& database,
                                         const trend::InterestPrefs& prefs);

} // namespace tendentia::trend_store
