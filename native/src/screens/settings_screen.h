// Domain: trend-crawler
#pragma once
// 巡回の設定の画面。行の値は web/app.js が集めて、設定の JSON にして送る
#include "support/expected.h"
#include "trend/crawler_config.h"
#include "trend/types.h"

#include <portus/json.hpp>
#include <portus/markup.hpp>

#include <string>

namespace tendentia::screens {

[[nodiscard]] portus::markup::Html settings_screen(const trend::CrawlerConfig& config);
[[nodiscard]] portus::markup::Html source_row(const trend::Source& source);
[[nodiscard]] trend::Source new_source(); // 「ソースを追加」で足す行。id は毎回違う

// 送られた設定を確かめる。違えば、どの行のどこを直すかを画面に出せる文で返す
[[nodiscard]] support::Expected<trend::CrawlerConfig> read_settings(const portus::Json& written);

} // namespace tendentia::screens
