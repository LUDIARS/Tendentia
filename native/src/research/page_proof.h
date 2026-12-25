// Domain: trend-analysis
#pragma once
// Grok が挙げたページを自分で開き、書いてあることを確かめる。Grok が書いたことは根拠にしない
#include "support/expected.h"
#include "support/utc_time.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::research {

// 公開のページを取る。内側のネットワークへは行かない (portus::web の公開の取得)
using PageReader = std::function<support::Expected<std::string>(const std::string& url)>;

struct TimeWindow {
    support::UtcTime from{};
    support::UtcTime until{};
};

struct PageClaim {
    std::string url;
    std::vector<std::string> any_words; // どれか 1 つがページにあること
    std::optional<std::string> value;   // あれば、この数もページにあること
    std::optional<TimeWindow> window;   // あれば、ページの日時がこの中にあること
};

struct PageProof {
    std::string site; // ホスト名
    std::optional<support::UtcTime> published_at;
};

[[nodiscard]] support::Expected<PageProof> prove_page(const PageClaim& claim,
                                                      const PageReader& read);

// タグ、script、style を除いた、比べるための文 (小文字、空白は 1 つ)
[[nodiscard]] std::string page_text(std::string_view html);
// 記事の日時。書いてある所が無ければ nullopt
[[nodiscard]] std::optional<support::UtcTime> page_time(std::string_view html);

} // namespace tendentia::research
