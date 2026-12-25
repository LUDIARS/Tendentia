// Domain: trend-analysis
#pragma once
// 朝の報告のフォルダを読んで、集計を書き出すコマンド。サービスとは別に、いつ動かしてもよい
//   morning-summary  --reports <フォルダ> --out <フォルダ>
//     YYYY-MM-DD.md を全部読み、trend-summary.json と doc-sections.json を書く
//   audience-compare --root <フォルダ> --date <YYYY-MM-DD> --topics <JSON>
//                    [--current <JSON>] [--previous <JSON>] [--other <JSON か フォルダ>] [--output
//                    <JSON>]
//     その日と前日の年代・層別の一覧を比べる。もうあるファイルには書かない
#include "support/expected.h"
#include "support/utc_time.h"

#include <span>
#include <string>
#include <string_view>

namespace tendentia::morning {

[[nodiscard]] bool is_morning_command(std::string_view name);

// 成功なら、標準出力に出す文を返す。name は is_morning_command が true を返すもの
[[nodiscard]] support::Expected<std::string> run_morning_command(
    std::string_view name, std::span<const std::string_view> arguments, support::UtcTime now);

} // namespace tendentia::morning
