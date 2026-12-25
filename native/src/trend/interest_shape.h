// Domain: trend-crawler
#pragma once
// 興味の設定と、開いた記録の要求。間違いの一覧は Node 版 (zod) と同じ
#include "trend/interest.h"

#include <portus/json.hpp>
#include <portus/web/text/shape_check.hpp>

#include <optional>
#include <string>

namespace tendentia::trend {

struct ClickInput {
    std::string key;
    Genre genre = Genre::General;
    std::string source_id;
    std::optional<std::string> title; // ログインした人の傾向 (よく開いた話題) にだけ使う
};

// 違えば nullopt。間違いは check に入る
[[nodiscard]] std::optional<InterestPrefs> read_interest_prefs(
    const portus::Json& written, portus::web::js::ShapeChecker& check);
[[nodiscard]] std::optional<ClickInput> read_click_input(const portus::Json& written,
                                                         portus::web::js::ShapeChecker& check);
[[nodiscard]] portus::Json to_json(const InterestPrefs& prefs);
// 同じ言葉の重なりを 1 つにする
[[nodiscard]] InterestPrefs without_repeated_keywords(const InterestPrefs& prefs);

} // namespace tendentia::trend
