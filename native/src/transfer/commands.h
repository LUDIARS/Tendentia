// Domain: service-runtime
#pragma once
// Excubitor の data-export と data-import、Memoria からの 1 回きりの移行。どれも Tendentia
// を止めてから動かす
//   data-export   --output <絶対パス>
//   data-import   --input <絶対パス> --sha256 <64 桁の 16 進>
//   memoria-export --memoria-db <絶対パス> --output <絶対パス>
#include "support/expected.h"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace tendentia::transfer {

[[nodiscard]] bool is_transfer_command(std::string_view name);

// 成功なら、標準出力に出す文 (件数と SHA-256) を返す。失敗したら、作りかけのファイルと DB
// は残さない
//   name は is_transfer_command が true を返すもの。それ以外は失敗
[[nodiscard]] support::Expected<std::string> run_transfer_command(
    std::string_view name, std::span<const std::string_view> arguments,
    const std::filesystem::path& data_dir);

} // namespace tendentia::transfer
