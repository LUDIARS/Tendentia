// Domain: trend-analysis
#pragma once
// 保存してよい文字列か。アカウント名、X の URL、長い引用 (投稿の写しらしいもの) があれば断る
#include <string_view>

namespace tendentia::analysis {

[[nodiscard]] bool has_personal_mark(std::string_view text);

} // namespace tendentia::analysis
