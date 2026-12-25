// Domain: trend-analysis
#include "morning/doc_sections.h"
#include "morning/report_text.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <map>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace tendentia::morning {
namespace {

using CellKey = std::pair<std::string_view, std::string_view>; // 日付と分野

// 1 マスの状態。グラフのコードがこの 1 文字を読む
constexpr char kNewTopic = 'n';
constexpr char kContinued = 'c'; // 前日からの続き
constexpr char kAcross = 'm';    // 同じ日に、ほかの分野にも出た
constexpr char kMissing = 'x';   // 未取得

constexpr std::string_view kTitle = "朝の話題は日ごとにほぼ入れ替わる";

// グラフの、集計によらない部分。数字と文字は sources の行から描く
constexpr std::string_view kSetUp =
    R"js({({genres, days, datum}) => { const left = 158, y0 = 104, rh = 20, cw = 540 / days.length;)js"
    R"js( const total = days.reduce((s, d) => s + d.topics, 0), kept = days.reduce((s, d) => s + d.continued, 0);)js"
    R"js( const name = c => c === 'c' ? '前日からの続き' : c === 'x' ? '未取得' : c === 'm' ? '同じ日に他の分野にも出た話題' : '新しい話題';)js"
    R"js( const fill = c => c === 'c' ? 'var(--cds-chart-categorical-1)' : c === 'x' ? 'none' : 'var(--cds-chart-muted)';)js"
    R"js( const alpha = c => c === 'n' ? 0.3 : c === 'm' ? 0.85 : 1;)js";
constexpr std::string_view kBody =
    R"js(<text x='16' y='46' fontSize='12' fill='var(--cds-text-secondary)'>{`${days.length} 日・${genres.length} 分野の ${total} 話題のうち、同じ分野で前日から続いたのは ${kept} 件`}</text>)js"
    R"js(<g data-claude-anchor='legend'>)js"
    R"js(<rect x='16' y='58' width='12' height='12' rx='2' fill='var(--cds-chart-categorical-1)'/><text data-claude-text-id='legend-continued' x='33' y='68' fill='var(--cds-text-secondary)'>前日からの続き</text>)js"
    R"js(<rect x='126' y='58' width='12' height='12' rx='2' fill='var(--cds-chart-muted)' fillOpacity='0.85'/><text data-claude-text-id='legend-cross' x='143' y='68' fill='var(--cds-text-secondary)'>同じ日に他の分野にも出た話題</text>)js"
    R"js(<rect x='312' y='58' width='12' height='12' rx='2' fill='var(--cds-chart-muted)' fillOpacity='0.3'/><text data-claude-text-id='legend-new' x='329' y='68' fill='var(--cds-text-secondary)'>新しい話題</text>)js"
    R"js(<rect x='398' y='58' width='12' height='12' rx='2' fill='none' stroke='var(--cds-chart-axis)' strokeDasharray='2 2'/><text data-claude-text-id='legend-missing' x='415' y='68' fill='var(--cds-text-secondary)'>未取得</text>)js"
    R"js(</g>)js"
    R"js(<g data-claude-anchor='x-axis'>{days.map((d, i) => <text key={d.day} x={left + i * cw + cw / 2} y={y0 - 8} textAnchor='middle' fill='var(--cds-text-secondary)'>{d.tick}</text>)}</g>)js"
    R"js(<text data-claude-text-id='count-head' x='744' y={y0 - 8} textAnchor='end' fill='var(--cds-text-secondary)'>続き</text>)js"
    R"js({genres.map((g, gi) => <g key={g.genre} data-claude-anchor={`genre-${g.no}`}>)js"
    R"js(<text x={left - 8} y={y0 + gi * rh + 14} textAnchor='end' fill='var(--cds-text-primary)'>{g.genre}</text>)js"
    R"js({g.states.split('').map((c, i) => <rect key={i} x={left + i * cw + 1} y={y0 + gi * rh + 1} width={cw - 2} height={rh - 3} rx='2' fill={fill(c)} fillOpacity={alpha(c)} stroke={c === 'x' ? 'var(--cds-chart-axis)' : 'none'} strokeDasharray='2 2' {...datum(g, 'states')}><title>{`${g.genre} ${days.at(i).day} (${days.at(i).weekday}): ${name(c)}`}</title></rect>)})js"
    R"js(<text x='744' y={y0 + gi * rh + 14} textAnchor='end' fill={g.continued > 0 ? 'var(--cds-text-primary)' : 'var(--cds-text-secondary)'} {...datum(g, 'continued')}>{g.continued}</text>)js"
    R"js(</g>)})js"
    R"js(</svg>; }}</claude.Visualize>;)js";

std::set<CellKey> cells_across_genres(const std::vector<TopicThread>& threads) {
    std::set<CellKey> across;
    for (const TopicThread& thread : threads) {
        std::map<std::string_view, std::set<std::string_view>> genres_on;
        for (const TopicEntry* entry : thread.entries) genres_on[entry->date].insert(entry->genre);
        for (const auto& [date, genres] : genres_on) {
            if (genres.size() < 2) continue;
            for (const std::string_view genre : genres) across.emplace(date, genre);
        }
    }
    return across;
}

std::map<CellKey, char> cell_codes(const ReportSummary& summary) {
    const std::set<CellKey> across = cells_across_genres(summary.threads);
    std::map<CellKey, char> codes;
    for (const GenreDay& cell : summary.cells) {
        const CellKey key(cell.date, cell.genre);
        char code = across.contains(key) ? kAcross : kNewTopic;
        if (cell.state == CellState::Missing) code = kMissing;
        if (cell.state == CellState::Continued) code = kContinued;
        codes[key] = code;
    }
    return codes;
}

std::string literal(std::string_view text) {
    std::string quoted = "'";
    for (const char letter : text) {
        if (letter == '\\' || letter == '\'') quoted += '\\';
        quoted += letter;
    }
    return quoted + "'";
}

std::string genre_line(const GenreRow& row, std::span<const DayTotals> days,
                       const std::map<CellKey, char>& codes) {
    std::string states;
    for (const DayTotals& day : days) {
        const auto code = codes.find(CellKey(day.date, row.history.genre));
        states += code == codes.end() ? kMissing : code->second;
    }
    return std::format("{{no:{}, genre:{}, states:{}, continued:{}}}",
                       row.number ? std::to_string(*row.number) : "null",
                       literal(row.history.genre), literal(states),
                       std::ranges::count(states, kContinued));
}

std::string day_line(const DayTotals& day, bool has_tick) {
    const DateParts date = date_parts(day.date);
    const std::string label = std::format("{}/{}", date.month, date.day);
    return std::format("{{day:{}, tick:{}, weekday:{}, topics:{}, continued:{}}}", literal(label),
                       literal(has_tick ? label : ""), literal(weekday_of(day.date)), day.topics,
                       day.continued);
}

} // namespace

GridWidget grid_widget(const ReportSummary& summary) {
    constexpr std::size_t kMaxDays = 28;
    constexpr std::size_t kCrowdedDays = 16; // これより多ければ、日付は 1 日おきに書く
    constexpr std::size_t kRowHeight = 20;
    constexpr std::size_t kMargins = 120;
    const std::span<const DayTotals> days =
        std::span(summary.days).last(std::min(kMaxDays, summary.days.size()));
    const std::map<CellKey, char> codes = cell_codes(summary);
    const std::size_t ticks = days.size() > kCrowdedDays ? 2 : 1;

    std::vector<std::string> genre_lines;
    for (const GenreRow& row : summary.genres) genre_lines.push_back(genre_line(row, days, codes));
    std::vector<std::string> day_lines;
    for (std::size_t index = 0; index < days.size(); ++index)
        day_lines.push_back(day_line(days[index], index % ticks == 0));

    GridWidget widget;
    widget.code =
        "export default () => <claude.Visualize data-claude-component='genre-day-grid' "
        "sources={{genres:{kind:'data', data:[" +
        joined(genre_lines, ",") + "]}, days:{kind:'data', data:[" + joined(day_lines, ",") +
        "]}}}>";
    widget.code += kSetUp;
    widget.code += std::format(
        " return <svg viewBox='0 0 760 {}' role='img' aria-label='{}' fontSize='11'><text "
        "data-claude-text-id='title' x='16' y='26' fontSize='16' fontWeight='600' "
        "fill='var(--cds-text-primary)'>{}</text>",
        kMargins + summary.genres.size() * kRowHeight, kTitle, kTitle);
    widget.code += kBody;
    widget.caption = std::format(
        "朝の報告 {} 本 ({} 〜 {}) を tendentia-server morning-summary で集計",
        summary.report_dates.size(), summary.report_dates.front(), summary.latest_date());
    return widget;
}

} // namespace tendentia::morning
