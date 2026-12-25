// Domain: trend-analysis
#pragma once
// 朝の報告と、その集計を書き出すコマンド。巡回の記録は読むだけなので、サービスが動いていてもよい
//   morning-report   --reports <フォルダ>
//     巡回の記録から、最後に巡回した日の YYYY-MM-DD.md を書く。もうあれば書かない
//   morning-summary  --reports <フォルダ> --out <フォルダ>
//     YYYY-MM-DD.md を全部読み、trend-summary.json と doc-sections.json を書く
//   audience-compare --root <フォルダ> --date <YYYY-MM-DD> --topics <JSON>
//                    [--current <JSON>] [--previous <JSON>] [--other <JSON か フォルダ>] [--output
//                    <JSON>]
//     その日と前日の年代・層別の一覧を比べる。もうあるファイルには書かない
#include "support/expected.h"
#include "support/utc_time.h"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace tendentia::morning {

[[nodiscard]] bool is_morning_command(std::string_view name);

// 成功なら、標準出力に出す文を返す。name は is_morning_command が true を返すもの
[[nodiscard]] support::Expected<std::string> run_morning_command(
    std::string_view name, std::span<const std::string_view> arguments,
    const std::filesystem::path& data_dir, support::UtcTime now);

} // namespace tendentia::morning
