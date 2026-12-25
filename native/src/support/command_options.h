// Domain: native-foundation
#pragma once
// コマンドの引数 `--name value` を読む
#include "support/expected.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::support {

struct CommandOptionView {
    std::string_view name; // "--output"
    bool is_required = true;
};

// options のそれぞれを 1 回ずつまで受け付け、値を options の順に返す。省かれたものは空。
// 知らない名前、値の無いもの、要るのに無いものがあれば失敗
[[nodiscard]] Expected<std::vector<std::string>> read_options(
    std::span<const std::string_view> arguments, std::span<const CommandOptionView> options);

} // namespace tendentia::support
