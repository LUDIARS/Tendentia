// Domain: trend-crawler
#include "screens/outlook_screen.h"

#include "audience/age_mix.h"
#include "audience/head_count.h"
#include "audience/reach.h"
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
using portus::markup::checked;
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

// Claude の文。どれも証拠の番号を持つ
Html note_list(const TopicOutlook& topic, const OutlookView& view) {
    if (view.research == nullptr) return {};
    const auto found = view.research->notes.find(topic.topic.topic.key);
    if (found == view.research->notes.end() || found->second.empty()) return {};
    Html rows;
    for (const research::ContextNote& note : found->second) {
        std::string numbers;
        for (const int number : note.evidence) numbers += std::format("[{}]", number);
        rows += html(R"(<li>{} <span class="muted">{}</span></li>)", note.text, numbers);
    }
    return html(R"(<div class="to-notes"><strong>{}</strong><ul>{}</ul></div>)",
                "証拠からのまとめ (Claude)", rows);
}

Html cause_part(const TopicOutlook& topic, const OutlookView& view) {
    if (!topic.cause) return {};
    Html evidence;
    for (const analysis::Mention& mention : topic.cause->cause.evidence) {
        evidence += html(R"(<li>{} <span class="muted">{}・{}{}</span></li>)", mention.text,
                         mention.site_name, time_text(support::iso_text(mention.at)),
                         mention.is_from_grok ? "・Grok の調べ (ページは確認済み)" : "");
    }
    return html(R"({}<details class="to-cause"><summary>理由の手がかり ({} 件)</summary>{})"
                R"(<ol>{}</ol></details>)",
                note_list(topic, view), topic.cause->cause.evidence.size(), hint_line(*topic.cause),
                evidence);
}

// 1 万人より細かい数は、推定の幅より小さいので出さない
std::string people_text(double people) {
    constexpr double kUnit = 10'000;
    return portus::web::js::grouped_number(std::round(people / kUnit)) + "万人";
}

std::string reach_text(const audience::Reach& reach) {
    // 3 つの統計を掛けた 1 つの推定なので、独立した出どころは 1 つ
    const audience::Confidence confidence = audience::confidence_of(reach.people, 1);
    return std::format("約 {} ({}〜{}、信頼度は{})", people_text(reach.people.value),
                       people_text(reach.people.low), people_text(reach.people.high),
                       audience::confidence_label(confidence));
}

Html reach_line(const analysis::Topic& topic) {
    const audience::Reach* reach = audience::reach_of(topic.genre);
    if (reach == nullptr) return {};
    return html(R"(<p class="to-amount muted">刺さりうる人: {}。{}で、X も使う人</p>)",
                reach_text(*reach), audience::hobby_label(reach->hobby));
}

Html age_row(audience::AgeBand band, double share, std::string_view text) {
    return html(R"(<div class="to-stay to-age"><span class="to-when">{}</span>)"
                R"(<span class="tt-bar"><span data-style="width:{}%"></span></span>)"
                R"(<span>{}</span></div>)",
                audience::age_band_label(band), std::lround(share * 100), text);
}

Html usual_ages() {
    const audience::ByAge<audience::Range>& mix = audience::usual_mix();
    Html rows;
    for (const audience::AgeBand band : audience::all_age_bands()) {
        const audience::Range& share = mix.at(static_cast<std::size_t>(band));
        rows += age_row(band, share.value,
                        std::format("{} ({}〜{})", percent(share.value), percent(share.low),
                                    percent(share.high)));
    }
    return html(R"(<section><h3>{}</h3>{}</section>)", "X を使う人の年代", rows);
}

Html hobby_ages(trend::Genre genre) {
    const audience::Reach* reach = audience::reach_of(genre);
    if (reach == nullptr) return {};
    Html rows;
    for (const audience::AgeBand band : audience::all_age_bands()) {
        const double people = reach->by_age.at(static_cast<std::size_t>(band)).value;
        rows += age_row(band, people / reach->people.value, people_text(people));
    }
    return html(R"(<section><h3>{}で、X も使う人</h3><p class="muted">{}</p>{}</section>)",
                audience::hobby_label(reach->hobby), reach_text(*reach), rows);
}

// 話題ごとの差ではなく、分野ごとの土台。X の標本が無くても出せる
Html audience_part() {
    Html sources;
    for (const audience::PublicationView& publication : audience::publications())
        sources += html(R"(<li>{} {}</li>)", publication.name, publication.edition);
    Html parts = usual_ages();
    for (const trend::Genre genre :
         {trend::Genre::Game, trend::Genre::Manga, trend::Genre::Book, trend::Genre::Music})
        parts += hobby_ages(genre);
    return html(
        R"(<details class="tc-settings"><summary>年代と、刺さりうる人の数</summary>)"
        R"(<p class="tc-caution">公的な統計だけから出した、分野ごとの推定です。話題ごとの年代の差と、)"
        R"(声を出した人の数は、X の標本が無いので出せません。13〜79 歳だけを数えています。</p>)"
        R"(<div class="tt-grid">{}</div><ul class="to-scores muted">{}</ul></details>)",
        parts, sources);
}

Html topic_row(const TopicOutlook& topic, const OutlookView& view, bool is_hidden) {
    const analysis::Topic& facts = topic.topic.topic;
    Html stays;
    for (const int horizon : analysis::kHorizonDays) stays += stay_cell(topic, horizon);
    Html amounts;
    for (const AmountOutlook& amount : topic.amounts) amounts += amount_line(amount, view);
    amounts += reach_line(facts);
    return html(
        R"(<li class="to-topic{}"><div class="to-head"><span class="tt-dot" data-style="{}"></span>)"
        R"(<strong class="to-title">{}</strong><span class="muted">{}・{} サイト・{}・{}</span></div>)"
        R"(<div class="to-stays">{}</div>{}{}</li>)",
        is_hidden ? " hidden" : "", hue_style(facts.genre), facts.title,
        trend::genre_label(facts.genre), facts.site_count,
        analysis::momentum_label(topic.topic.momentum),
        analysis::age_label(topic.topic.segment_on(view.outlook->day).age), stays, amounts,
        cause_part(topic, view));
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

Html switch_row(std::string_view id, std::string_view label, const research::JobSetting& setting,
                bool has_cap) {
    const Html cap = has_cap ? html(R"(<label>1 日 <input type="number" min="1" max="50" )"
                                    R"(data-research-cap="{}" value="{}"> 件まで</label>)",
                                    id, setting.daily_cap)
                             : Html();
    return html(R"(<li><label><input type="checkbox" data-research-job="{}" {}> {}</label>{}</li>)",
                id, checked(setting.is_enabled), label, cap);
}

std::string run_text(const research::RunRecord& run) {
    const auto job = research::job_from_id(run.job);
    const std::string name = job ? std::string(research::job_label(*job)) : "理由の文 (Claude)";
    const std::string result =
        run.is_ok ? std::format("使えた {} 件、捨てた {} 件", run.kept, run.dropped)
                  : "失敗: " + run.reason;
    return std::format("{} {}: {}", analysis::day_text(run.finished_on), name, result);
}

} // namespace

Html research_form(const research::ResearchState& state) {
    Html rows;
    for (const grok::Job job : research::all_jobs())
        rows += switch_row(grok::job_id(job), research::job_label(job), state.settings.of(job),
                           !research::is_scheduled(job));
    rows += switch_row(research::kWriterJob, "理由と背景の文 (Claude)",
                       {.is_enabled = state.settings.is_writer_enabled,
                        .daily_cap = state.settings.writer_daily_cap},
                       true);
    Html notices;
    const auto add_notice = [&](bool is_shown, std::string_view text) {
        if (is_shown) notices += html(R"(<p class="tc-error">{}</p>)", text);
    };
    add_notice(!state.grok_problem.empty(), "Grok の仕事は止まっています: " + state.grok_problem);
    add_notice(state.is_grok_stopped, "Grok が続けて失敗したので、今日はもう頼みません");
    add_notice(state.is_writer_stopped, "Claude が続けて失敗したので、今日はもう頼みません");
    Html recent;
    for (const research::RunRecord& run : state.recent)
        recent += html(R"(<li>{}</li>)", run_text(run));
    return html(
        R"(<ul class="to-switches">{}</ul><button type="button" data-save-research>保存</button> )"
        R"(<span id="researchStatus" class="muted"></span>{}<ul class="to-scores">{}</ul>)",
        rows, notices, recent);
}

Html outlook_screen(const OutlookView& view) {
    const Html research =
        view.research == nullptr
            ? Html()
            : html(R"(<details class="tc-settings"><summary>Grok と Claude に頼む仕事</summary>)"
                   R"(<div id="researchForm">{}</div></details>)",
                   research_form(*view.research));
    if (view.outlook == nullptr) {
        Html notice = empty_notice("見通しはまだありません。朝 7 時より後の巡回が終わると作ります");
        notice += research;
        return notice;
    }
    const analysis::Outlook& outlook = *view.outlook;
    const Html shortage = outlook.stay_shortage.empty()
                              ? Html()
                              : html(R"(<p class="tc-caution">残る確率はまだ出せません: {}</p>)",
                                     outlook.stay_shortage);
    return html(
        R"(<div class="to-view"><p class="tc-caution">{} の朝の時点。過去に似た話題がどれだけ残ったかを)"
        R"(数えた割合で、幅は 90% の範囲です。外れは 0 が満点で、小さいほど当たっています。</p>{}{})"
        R"(<div class="tt-grid">{}{}</div>{}{}</div>)",
        analysis::day_text(outlook.day), shortage, topic_list(view),
        score_list("前もって出した予測の答え合わせ", outlook.scores),
        score_list("過去の記録で試した答え合わせ", outlook.replay_scores), audience_part(),
        research);
}

} // namespace tendentia::screens
