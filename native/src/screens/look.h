// Domain: trend-crawler
#pragma once
// 画面の部品で共通の見た目。HTML は portus::markup
// だけで作るので、外から来た文字がタグになることは無い
//   値の要る style は書けない。data-style に入れておき、web/app.js が style に移す
#include "trend/types.h"

#include <portus/markup.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace tendentia::screens {

[[nodiscard]] int genre_hue(trend::Genre genre); // 色相。近いジャンルが隣り合わないように振る
[[nodiscard]] std::string hue_style(trend::Genre genre); // "--tm-h:216"
[[nodiscard]] std::string_view kind_label(trend::SourceKind kind);
// "10/14 18:00" (日本時間)。読めなければ、そのまま返す
[[nodiscard]] std::string time_text(std::string_view iso);

[[nodiscard]] portus::markup::Html empty_notice(std::string_view text);
// url があれば、別のタブで開くリンク
[[nodiscard]] portus::markup::Html title_link(std::string_view title,
                                              const std::optional<std::string>& url);

} // namespace tendentia::screens
