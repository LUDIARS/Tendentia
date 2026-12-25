// Domain: trend-analysis
#pragma once
// 話題が広がり始めた時刻と、そのころの見出しから、きっかけの手がかりを集める。文章は書かない
//   出すのは「証拠の一覧」と「きっかけの種類の候補」まで。どれが本当の理由かは決めない
#include "analysis/headline.h"
#include "support/utc_time.h"
#include "trend/types.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::analysis {

struct Mention {
    std::string text;
    std::string site;
    std::string site_name;
    trend::Genre genre = trend::Genre::General;
    support::UtcTime at{};     // その媒体の一覧で、初めて見えた時刻
    bool is_from_grok = false; // Grok が挙げ、こちらでページを確かめたもの。text は Grok の要約
};

enum class Trigger : std::uint8_t {
    Broadcast,
    Release,
    Announcement,
    Match,
    Award,
    Accident,
    Anniversary,
    Spread,
};
inline constexpr std::size_t kTriggerCount = 8;
[[nodiscard]] const std::array<Trigger, kTriggerCount>& all_triggers();
[[nodiscard]] std::string_view trigger_id(Trigger trigger);
[[nodiscard]] std::optional<Trigger> trigger_from_id(std::string_view id);
[[nodiscard]] std::string_view trigger_label(Trigger trigger);

struct TriggerHint {
    Trigger trigger = Trigger::Announcement;
    std::int64_t site_count = 0; // その言葉のある見出しを出した媒体の数

    bool operator==(const TriggerHint&) const = default;
};

struct Cause {
    support::UtcTime started_at{};     // 媒体が増え始めた 6 時間の、最初の見出しの時刻
    bool is_start_known = false;       // 見た期間の初めからもう出ていたら、本当の始まりは分からない
    std::vector<Mention> evidence;     // 始まりの 24 時間前から 6 時間後まで。早い順
    std::vector<TriggerHint> triggers; // 2 つ以上の媒体にあったもの。多い順
    std::vector<trend::Genre> genres;  // 見出しの多い順
};

inline constexpr std::chrono::days kCauseWindow{7};
inline constexpr std::size_t kMinEvidence = 2; // これより少なければ「分からない」とする

// mentions は、この話題の見出しだけ。早い順。証拠が 2 つの媒体に足りなければ nullopt
[[nodiscard]] std::optional<Cause> find_cause(std::span<const Mention> mentions,
                                              support::UtcTime window_start);

} // namespace tendentia::analysis
