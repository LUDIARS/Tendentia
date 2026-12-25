// Domain: trend-crawler
#include "screens/outlook_screen.h"

#include "screens/look.h"
#include "trend/types.h"

#include <portus/web/text/grouped_number.hpp>

#include <cmath>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

namespace tendentia::screens {
namespace {

using analysis::AmountOutlook;
using analysis::AmountScore;
using analysis::RecordedForecast;
using analysis::Scores;
using analysis::StayScore;
using analysis::TopicOutlook;
using portus::markup::html;
using portus::markup::Html;

constexpr std::size_t kVisibleTopics = 40; // 残りは「残り n 件を表示」で出す

std::string_view horizon_label(int days) {
    return days == 1 ? "明日" : days == 3 ? "3 日後" : "7 日後";
}

std::string percent(double ratio) { return std::format("{}%", std::lround(ratio * 100)); }

std::string amount_text(double amount) {
    return portus::web::js::grouped_number(std::round(amount));
}

std::string_view direction_label(analysis::Direction direction) {
    switch (direction) {
        case analysis::Direction::Rising: return "これから増えそう";
        case analysis::Direction::Peak: return "頂点のあたり";
        case analysis::Direction::Flat: return "横ばい";
        case analysis::Direction::Falling: return "これから減りそう";
    }
    return "";
}

Html stay_cell(const TopicOutlook& topic, int horizon) {
    const auto found = topic.stay.find(horizon);
    if (found == topic.stay.end()) {
        return html(R"(<div class="to-stay"><span class="to-when">{}</span>)"
                    R"(<span class="muted">出せない</span></div>)",
                    horizon_label(horizon));
    }
    const RecordedForecast& forecast = found->second;
    return html(R"(<div class="to-stay" title="{} の話題 {} 件から">)"
                R"(<span class="to-when">{}</span><span class="tt-bar">)"
                R"(<span data-style="width:{}%"></span></span>)"
                R"(<strong>{}</strong><span class="muted">{}〜{}</span></div>)",
                forecast.basis, forecast.sample_count, horizon_label(horizon),
                std::lround(forecast.value * 100), percent(forecast.value), percent(forecast.low),
                percent(forecast.high));
}

Html amount_line(const AmountOutlook& amount, const OutlookView& view) {
    const auto name = view.source_names.find(amount.source_id);
    std::string next;
    for (const RecordedForecast& forecast : amount.forecasts) {
        if (forecast.horizon_days != analysis::kHorizonDays.front()) continue;
        next =
            std::format("。明日は {}〜{}", amount_text(forecast.low), amount_text(forecast.high));
    }
    return html(
        R"(<p class="to-amount muted">{}: {}{}{}</p>)",
        name == view.source_names.end() ? amount.source_id : name->second, amount_text(amount.last),
        amount.direction ? "、" + std::string(direction_label(*amount.direction)) : std::string(),
        next);
}

Html hint_line(const analysis::TopicCause& found) {
    std::string line;
    const auto add = [&](const std::string& text) { line += (line.empty() ? "" : "。") + text; };
    std::string kinds;
    for (const analysis::TriggerHint& hint : found.cause.triggers)
        kinds += std::format("{}{} ({} 媒体)", kinds.empty() ? "" : "、",
                             analysis::trigger_label(hint.trigger), hint.site_count);
    add(kinds.empty() ? "きっかけの種類は分からない" : "きっかけの候補: " + kinds);
    const std::string start = time_text(support::iso_text(found.cause.started_at));
    add(found.cause.is_start_known ? start + " ごろから広がった" : start + " より前から出ていた");
    if (found.seen_before) add("前に出ていたのは " + analysis::day_text(*found.seen_before));
    std::string related;
    for (const std::string& title : found.related) related += (related.empty() ? "" : "、") + title;
    if (!related.empty()) add("一緒に出ている話題: " + related);
    return html(R"(<p class="to-amount">{}</p>)", line);
}

Html cause_part(const TopicOutlook& topic) {
    if (!topic.cause) return {};
    Html evidence;
    for (const analysis::Mention& mention : topic.cause->cause.evidence) {
        evidence += html(R"(<li>{} <span class="muted">{}・{}</span></li>)", mention.text,
                         mention.site_name, time_text(support::iso_text(mention.at)));
    }
    return html(R"(<details class="to-cause"><summary>理由の手がかり ({} 件)</summary>{})"
                R"(<ol>{}</ol></details>)",
                topic.cause->cause.evidence.size(), hint_line(*topic.cause), evidence);
}

Html topic_row(const TopicOutlook& topic, const OutlookView& view, bool is_hidden) {
    const analysis::Topic& facts = topic.topic.topic;
    Html stays;
    for (const int horizon : analysis::kHorizonDays) stays += stay_cell(topic, horizon);
    Html amounts;
    for (const AmountOutlook& amount : topic.amounts) amounts += amount_line(amount, view);
    return html(
        R"(<li class="to-topic{}"><div class="to-head"><span class="tt-dot" data-style="{}"></span>)"
        R"(<strong class="to-title">{}</strong><span class="muted">{}・{} サイト・{}・{}</span></div>)"
        R"(<div class="to-stays">{}</div>{}{}</li>)",
        is_hidden ? " hidden" : "", hue_style(facts.genre), facts.title,
        trend::genre_label(facts.genre), facts.site_count,
        analysis::momentum_label(topic.topic.momentum),
        analysis::age_label(topic.topic.segment_on(view.outlook->day).age), stays, amounts,
        cause_part(topic));
}

Html topic_list(const OutlookView& view) {
    Html rows;
    std::size_t count = 0;
    for (const TopicOutlook& topic : view.outlook->topics)
        rows += topic_row(topic, view, count++ >= kVisibleTopics);
    Html more;
    if (count > kVisibleTopics) {
        more = html(
            R"(<button type="button" class="ghost tc-more" data-more>残り {} 件を表示</button>)",
            count - kVisibleTopics);
    }
    return html(R"(<ul class="to-topics">{}</ul>{})", rows, more);
}

std::string_view verdict(bool is_useful) { return is_useful ? "目安になる" : "目安にならない"; }

Html stay_score(const StayScore& score) {
    return html(
        R"(<li>{}に残るか: {} 件で外れ {} (今のままと言うだけなら {}、全体の割合だけなら {})。)"
        R"(<strong>{}</strong></li>)",
        horizon_label(score.horizon_days), score.count, std::format("{:.3f}", score.brier),
        std::format("{:.3f}", score.unchanged_brier), std::format("{:.3f}", score.overall_brier),
        verdict(score.is_useful()));
}

Html amount_score(const AmountScore& score) {
    return html(R"(<li>{}の値: {} 件で、幅に入ったのは {} (目標 90%)。外れ {} (今のままなら {})。)"
                R"(<strong>{}</strong></li>)",
                horizon_label(score.horizon_days), score.count, percent(score.in_range),
                std::format("{:.3f}", score.error), std::format("{:.3f}", score.unchanged_error),
                verdict(score.is_useful()));
}

Html score_list(std::string_view title, const Scores& scores) {
    Html rows;
    for (const StayScore& score : scores.stay) rows += stay_score(score);
    for (const AmountScore& score : scores.amount) rows += amount_score(score);
    if (scores.stay.empty() && scores.amount.empty())
        rows = html(R"(<li class="muted">{}</li>)", "まだ答えの出た予測が無い");
    return html(R"(<section><h3>{}</h3><ul class="to-scores">{}</ul></section>)", title, rows);
}

} // namespace

Html outlook_screen(const OutlookView& view) {
    if (view.outlook == nullptr)
        return empty_notice("見通しはまだありません。朝 7 時より後の巡回が終わると作ります");
    const analysis::Outlook& outlook = *view.outlook;
    const Html shortage = outlook.stay_shortage.empty()
                              ? Html()
                              : html(R"(<p class="tc-caution">残る確率はまだ出せません: {}</p>)",
                                     outlook.stay_shortage);
    return html(
        R"(<div class="to-view"><p class="tc-caution">{} の朝の時点。過去に似た話題がどれだけ残ったかを)"
        R"(数えた割合で、幅は 90% の範囲です。外れは 0 が満点で、小さいほど当たっています。</p>{}{})"
        R"(<div class="tt-grid">{}{}</div></div>)",
        analysis::day_text(outlook.day), shortage, topic_list(view),
        score_list("前もって出した予測の答え合わせ", outlook.scores),
        score_list("過去の記録で試した答え合わせ", outlook.replay_scores));
}

} // namespace tendentia::screens
