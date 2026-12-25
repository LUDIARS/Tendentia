// Domain: service-runtime
#pragma once
// 一覧とマップの応答を覚えておき、データが変わっていなければ組み立て直さずに返す
//   変わったかは、要求のたびに DB へ軽く問い合わせて決める (だれが書いても気付ける)
// Thread-safety: thread-safe。組み立てる間は、ほかの要求を待たせる (同じものを 2
// 度組み立てないため)
#include "support/utc_time.h"
#include "trend/trend_map.h"
#include "trend/types.h"

#include <lapilli/sqlite.hpp>

#include <cstddef>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace tendentia::app {

// 取得の記録と設定の版。一覧はこれだけで決まる
[[nodiscard]] std::string data_version(lapilli::sqlite::Database& database);
// データの版に、開いた記録 (user_id が無ければサイト全体) と、1 時間刻みの時刻を足したもの
[[nodiscard]] std::string map_version(lapilli::sqlite::Database& database,
                                      const std::optional<std::string>& user_id,
                                      support::UtcTime now);

class ViewCache {
public:
    // ログインした人ごとのマップも入るので、上限を置く
    explicit ViewCache(std::size_t max_bodies = 64);

    [[nodiscard]] std::string overview_body(lapilli::sqlite::Database& database, bool is_busy);
    [[nodiscard]] std::string map_body(lapilli::sqlite::Database& database,
                                       const std::optional<std::string>& user_id, bool is_busy,
                                       support::UtcTime now);
    // 覚えてある一覧から、そのつど組み立てる
    [[nodiscard]] trend::TrendMap map(lapilli::sqlite::Database& database,
                                      const std::optional<std::string>& user_id,
                                      support::UtcTime now);
    // 設定が壊れていれば std::runtime_error
    [[nodiscard]] std::shared_ptr<const trend::Overview> overview(
        lapilli::sqlite::Database& database);

private:
    struct Body {
        std::string name;
        std::string version;
        std::string text;
    };
    // どちらも mutex_ を持って呼ぶ
    [[nodiscard]] std::shared_ptr<const trend::Overview> current_overview(
        lapilli::sqlite::Database& database);
    [[nodiscard]] trend::TrendMap current_map(lapilli::sqlite::Database& database,
                                              const std::optional<std::string>& user_id,
                                              support::UtcTime now);
    [[nodiscard]] std::string body(const std::string& name, const std::string& version,
                                   const std::function<std::string()>& build);

    std::size_t max_bodies_;
    std::mutex mutex_;
    std::string overview_version_;
    std::shared_ptr<const trend::Overview> overview_;
    std::list<Body> bodies_; // 最近使ったものが後ろ
};

} // namespace tendentia::app
