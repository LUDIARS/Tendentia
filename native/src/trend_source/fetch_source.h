// Domain: trend-crawler
#pragma once
// 取得元 1 つを取りに行き、順位付きの一覧にする
#include "support/expected.h"
#include "support/utc_time.h"
#include "trend_source/ranking.h"

#include <portus/web/net/patience.hpp>

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

namespace tendentia::trend_source {

// 外との通信。テストのときだけ差し替える
struct PageAccess {
    std::function<support::Expected<std::string>(const std::string& url, std::string_view accept)>
        get;
    std::function<support::Expected<std::string>(const std::string& url, const std::string& json)>
        post;
};

// 利用者が URL を変えられる GET は、公開のアドレスかを調べてからつなぐ。POST
// は決まった公式の口だけに使う
//   cancel が立つと、待ちを打ち切って失敗で戻る。完了まで戻らないので、ワーカースレッドから呼ぶ
[[nodiscard]] PageAccess public_pages(portus::web::net::CancelFlag cancel);

[[nodiscard]] support::Expected<Ranking> fetch_source(const trend::Source& source,
                                                      std::size_t limit, support::UtcTime now,
                                                      const PageAccess& pages);

} // namespace tendentia::trend_source
