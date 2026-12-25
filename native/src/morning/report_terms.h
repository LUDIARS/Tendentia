// Domain: trend-analysis
#pragma once
// 話題の文から、日をまたいで同じ話題かを比べるための語を取り出す。LLM は使わない
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::morning {

struct Terms {
    std::vector<std::string> strong; // 1 つ重なれば同じ話題。かぎ括弧の中の作品名、商品名、言葉
    std::vector<std::string> weak;   // 2 つ以上重なれば同じ話題。片仮名、英字、漢字の続き
};

// どちらも、無ければ空
[[nodiscard]] Terms extract_terms(std::string_view topic, std::string_view attention);
// 「… - 媒体名」「…|媒体名」「…(媒体名)」の終わりを、付いているだけ取り除く
[[nodiscard]] std::string strip_site_suffix(std::string_view title);

} // namespace tendentia::morning
