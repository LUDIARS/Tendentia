// Domain: trend-analysis
#include "analysis/cause.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace tendentia::analysis {
namespace {

constexpr std::chrono::hours kBucket{6};

struct TriggerWordsView {
    Trigger trigger;
    std::string_view id;
    std::string_view label;
    std::array<std::string_view, 9> words; // 余りは空
};
constexpr std::array<TriggerWordsView, kTriggerCount> kTriggers{{
    {Trigger::Broadcast,
     "broadcast",
     "放送",
     {"放送", "最終回", "番組", "出演", "ドラマ化", "オンエア", "生中継", "配信番組", "紅白"}},
    {Trigger::Release,
     "release",
     "発売",
     {"発売", "リリース", "配信開始", "新曲", "新刊", "予約開始", "公開初日", "販売開始", "上映"}},
    {Trigger::Announcement,
     "announcement",
     "発表",
     {"発表", "解禁", "決定", "告知", "制作決定", "明らかに", "会見", "予告", "公表"}},
    {Trigger::Match,
     "match",
     "試合",
     {"優勝", "決勝", "勝利", "試合", "敗れ", "連勝", "ゴール", "金メダル", "開幕"}},
    {Trigger::Award,
     "award",
     "受賞",
     {"受賞", "大賞", "ノミネート", "最優秀", "表彰", "殿堂", "グランプリ", "", ""}},
    {Trigger::Accident,
     "accident",
     "事故や中止",
     {"事故", "障害", "火災", "地震", "中止", "延期", "停止", "不具合", "回収"}},
    {Trigger::Anniversary,
     "anniversary",
     "記念日",
     {"記念日", "周年", "生誕", "の日", "誕生日", "没後", "", "", ""}},
    {Trigger::Spread,
     "spread",
     "投稿の広がり",
     {"バズ", "拡散", "話題に", "SNSで", "Xで", "TikTokで", "反響", "トレンド入り", "ミーム"}},
}};

const TriggerWordsView& facts_of(Trigger trigger) {
    return *std::ranges::find(kTriggers, trigger, &TriggerWordsView::trigger);
}

bool mentions_trigger(std::string_view text, const TriggerWordsView& trigger) {
    return std::ranges::any_of(
        trigger.words, [&](std::string_view word) { return !word.empty() && text.contains(word); });
}

using SitesByBucket = std::map<std::int64_t, std::set<std::string_view>>;

// いちばん媒体の多い 6 時間から、少なくなるまでさかのぼる
std::int64_t starting_bucket(const SitesByBucket& buckets) {
    constexpr double kQuiet = 0.25; // 山の 4 分の 1 まで減れば、始まる前と見る
    auto at = std::ranges::max_element(buckets, {},
                                       [](const auto& bucket) { return bucket.second.size(); });
    const double quiet = kQuiet * static_cast<double>(at->second.size());
    while (at != buckets.begin()) {
        const auto before = std::prev(at);
        if (before->first != at->first - 1 || static_cast<double>(before->second.size()) <= quiet)
            break;
        at = before;
    }
    return at->first;
}

// 早い順のまま、同じ見出しは 1 つにし、媒体ごとに 2 つまで
std::vector<Mention> pick_evidence(std::span<const Mention> mentions, support::UtcTime started_at) {
    constexpr std::chrono::hours kBefore{24};
    constexpr std::chrono::hours kAfter{6};
    constexpr std::size_t kMaxEvidence = 12;
    constexpr int kMaxPerSite = 2;
    std::vector<Mention> picked;
    std::set<std::string_view> texts;
    std::map<std::string_view, int> per_site;
    for (const Mention& mention : mentions) {
        if (mention.at < started_at - kBefore || mention.at > started_at + kAfter) continue;
        if (picked.size() == kMaxEvidence || per_site[mention.site] == kMaxPerSite) continue;
        if (!texts.insert(mention.text).second) continue;
        ++per_site[mention.site];
        picked.push_back(mention);
    }
    return picked;
}

std::vector<TriggerHint> hints_in(std::span<const Mention> evidence) {
    constexpr std::int64_t kMinSites = 2;
    std::vector<TriggerHint> hints;
    for (const TriggerWordsView& trigger : kTriggers) {
        std::set<std::string_view> sites;
        for (const Mention& mention : evidence)
            if (mentions_trigger(mention.text, trigger)) sites.insert(mention.site);
        if (std::ssize(sites) >= kMinSites)
            hints.push_back({.trigger = trigger.trigger, .site_count = std::ssize(sites)});
    }
    std::ranges::stable_sort(hints, std::greater(), &TriggerHint::site_count);
    return hints;
}

std::vector<trend::Genre> genres_in(std::span<const Mention> mentions) {
    std::map<trend::Genre, std::size_t> counts;
    for (const Mention& mention : mentions) ++counts[mention.genre];
    std::vector<trend::Genre> genres;
    for (const auto& [genre, count] : counts) genres.push_back(genre);
    std::ranges::stable_sort(genres, std::greater(),
                             [&](trend::Genre genre) { return counts.at(genre); });
    return genres;
}

} // namespace

const std::array<Trigger, kTriggerCount>& all_triggers() {
    static constexpr std::array<Trigger, kTriggerCount> kAll = [] {
        std::array<Trigger, kTriggerCount> all{};
        std::ranges::transform(kTriggers, all.begin(), &TriggerWordsView::trigger);
        return all;
    }();
    return kAll;
}

std::string_view trigger_id(Trigger trigger) { return facts_of(trigger).id; }
std::string_view trigger_label(Trigger trigger) { return facts_of(trigger).label; }

std::optional<Trigger> trigger_from_id(std::string_view id) {
    const auto* const found = std::ranges::find(kTriggers, id, &TriggerWordsView::id);
    return found == kTriggers.end() ? std::nullopt : std::optional(found->trigger);
}

std::optional<Cause> find_cause(std::span<const Mention> mentions, support::UtcTime window_start) {
    if (mentions.empty()) return std::nullopt;
    SitesByBucket buckets;
    for (const Mention& mention : mentions)
        buckets[(mention.at - window_start) / kBucket].insert(mention.site);
    const std::int64_t bucket = starting_bucket(buckets);
    const auto first = std::ranges::find_if(mentions, [&](const Mention& mention) {
        return (mention.at - window_start) / kBucket == bucket;
    });
    Cause cause{.started_at = first->at,
                .is_start_known = bucket > 0,
                .evidence = pick_evidence(mentions, first->at),
                .triggers = {},
                .genres = genres_in(mentions)};
    std::set<std::string_view> sites;
    for (const Mention& mention : cause.evidence) sites.insert(mention.site);
    if (sites.size() < kMinEvidence) return std::nullopt;
    cause.triggers = hints_in(cause.evidence);
    return cause;
}

} // namespace tendentia::analysis
