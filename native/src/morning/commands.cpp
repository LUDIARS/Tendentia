// Domain: trend-analysis
#include "morning/commands.h"

#include "morning/audience_transition.h"
#include "morning/daily_report.h"
#include "morning/doc_sections.h"
#include "morning/evidence_sites.h"
#include "morning/report_summary.h"
#include "morning/report_text.h"
#include "morning/report_writer.h"
#include "store/database.h"
#include "support/command_options.h"
#include "support/file_text.h"
#include "support/path_text.h"
#include "trend_store/overview.h"
#include "trend_store/settings.h"

#include <lapilli/sqlite.hpp>

#include <portus/json.hpp>
#include <portus/text.hpp>
#include <portus/web/text/pretty_json.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <set>
#include <system_error>
#include <utility>
#include <vector>

namespace tendentia::morning {
namespace {

using portus::Json;
using std::filesystem::path;
using support::Expected;
using support::failure;
using support::Unexpected;

constexpr std::string_view kReportSuffix = ".md";

std::string shown(const path& file) { return support::utf8_from_path(file.filename()); }

Expected<std::string> read_text(const path& file) {
    const std::optional<std::string> bytes = support::read_file(file);
    if (!bytes) return failure(shown(file) + " を読めません");
    return portus::utf8_decode_lossy(*bytes); // 先頭の BOM は除く
}

Expected<Json> read_json(const path& file) {
    const Expected<std::string> text = read_text(file);
    if (!text) return Unexpected(text.error());
    try {
        return Json::parse(*text);
    } catch (const portus::JsonError& error) {
        return failure(shown(file) + " は JSON ではありません: " + error.what());
    }
}

// フォルダの YYYY-MM-DD.md。早い順
Expected<std::vector<path>> report_files(const path& folder) {
    std::error_code error;
    std::vector<path> files;
    for (std::filesystem::directory_iterator at(folder, error), end; !error && at != end;
         at.increment(error)) {
        const std::string name = shown(at->path());
        if (name.ends_with(kReportSuffix) &&
            is_date(std::string_view(name).substr(0, name.size() - kReportSuffix.size())))
            files.push_back(at->path());
    }
    if (error || files.empty()) return failure("報告 (YYYY-MM-DD.md) が見つかりません");
    std::ranges::sort(files);
    return files;
}

Expected<std::vector<DailyReport>> read_reports(const path& folder) {
    const Expected<std::vector<path>> files = report_files(folder);
    if (!files) return Unexpected(files.error());
    std::vector<DailyReport> reports;
    for (const path& file : *files) {
        const std::string name = shown(file);
        const Expected<std::string> text = read_text(file);
        if (!text) return Unexpected(text.error());
        Expected<DailyReport> report = parse_report(*text, name);
        if (!report) return Unexpected(report.error());
        if (report->date + std::string(kReportSuffix) != name)
            return failure(name + ": 見出しの日付 " + report->date + " がファイル名と違います");
        reports.push_back(std::move(report).value());
    }
    return reports;
}

std::string file_text(const Json& written) { return portus::web::js::pretty_json(written) + "\n"; }

Expected<std::string> write_summary(std::span<const std::string_view> arguments) {
    constexpr std::array<support::CommandOptionView, 2> kOptions{
        {{.name = "--reports"}, {.name = "--out"}}};
    const auto options = support::read_options(arguments, kOptions);
    if (!options) return Unexpected(options.error());
    const Expected<std::vector<DailyReport>> reports =
        read_reports(support::path_from_utf8(options->front()));
    if (!reports) return Unexpected(reports.error());

    const ReportSummary summary = summarize(*reports);
    const std::string summary_text = file_text(to_json(summary));
    const std::string sections_text = file_text(doc_sections(summary));
    if (has_personal(summary_text) || has_personal(sections_text))
        return failure("集計に個人を指す文字列が残っているので、書き出しません");
    const path folder = support::path_from_utf8(options->back());
    std::error_code error; // 作れなければ、次の書き込みが失敗する
    std::filesystem::create_directories(folder, error);
    if (!support::replace_file(folder / "trend-summary.json", summary_text) ||
        !support::replace_file(folder / "doc-sections.json", sections_text))
        return failure("集計を書き出せません");
    return std::format("morning-summary: {} 本 ({} 〜 {}) を集計しました\n", reports->size(),
                       summary.report_dates.front(), summary.latest_date());
}

Expected<std::string> write_morning_report(std::span<const std::string_view> arguments,
                                           const path& data_dir, support::UtcTime now) {
    constexpr std::array<support::CommandOptionView, 1> kOptions{{{.name = "--reports"}}};
    const auto options = support::read_options(arguments, kOptions);
    if (!options) return Unexpected(options.error());
    const path database_file = data_dir / store::kDatabaseFile;
    if (!std::filesystem::exists(database_file)) return failure("巡回の記録がありません");
    lapilli::sqlite::OpenOptions read_only;
    read_only.read_only = true;
    lapilli::sqlite::Database database =
        lapilli::sqlite::Database::open(support::utf8_from_path(database_file), read_only);
    const auto config = trend_store::load_crawler_config(database);
    if (!config) return Unexpected(config.error());
    const auto report = write_report(trend_store::build_overview(database, *config),
                                     analysis::SourceBook(*config), now);
    if (!report) return Unexpected(report.error());
    if (has_personal(report->text))
        return failure("報告に個人を指す文字列があるので、書き出しません");
    const path file = support::path_from_utf8(options->front()) /
                      support::path_from_utf8(report->date + std::string(kReportSuffix));
    if (!support::create_file(file, report->text))
        return failure(shown(file) + " がもうあるか、書けません");
    return "morning-report: " + shown(file) + " を書きました\n";
}

struct MorningTopics {
    std::set<std::string, std::less<>> topics;
    std::vector<path> files;
};

constexpr std::string_view kNoTopics = "別の系列の話題がありません";

// 報告の「- 話題：…」の行
void add_topic_lines(const std::string& text, std::set<std::string, std::less<>>& topics) {
    for (std::size_t begin = 0; begin < text.size();) {
        const std::size_t end = std::min(text.find('\n', begin), text.size());
        const std::string_view line = std::string_view(text).substr(begin, end - begin);
        for (const std::string_view head : {"- 話題:", "- 話題："}) {
            if (!line.starts_with(head)) continue;
            std::string topic = js_trim(line.substr(head.size()));
            if (!topic.empty()) topics.insert(std::move(topic));
        }
        begin = end + 1;
    }
}

Expected<MorningTopics> topics_in_reports(const path& folder, const std::string& date) {
    Expected<std::vector<path>> files = report_files(folder);
    if (!files) return Unexpected(files.error());
    MorningTopics morning;
    for (const path& file : *files) {
        const std::string name = shown(file);
        if (name > date + std::string(kReportSuffix)) continue;
        const Expected<std::string> text = read_text(file);
        if (!text) return Unexpected(text.error());
        const std::string day = name.substr(0, name.size() - kReportSuffix.size());
        if (!text->starts_with("# Tendentia") || !text->contains(day))
            return failure(name + " は朝の報告ではありません");
        add_topic_lines(*text, morning.topics);
        morning.files.push_back(file);
    }
    if (morning.topics.empty()) return failure(std::string(kNoTopics));
    return morning;
}

// {"otherSeries": {"items": [{"date", "topic"}]}}
Expected<MorningTopics> topics_in_series(const path& file, const std::string& date) {
    const Expected<Json> written = read_json(file);
    if (!written) return Unexpected(written.error());
    MorningTopics morning{.topics = {}, .files = {file}};
    for (const Json& row : written->at("otherSeries").at("items").items()) {
        const std::string& day = row.at("date").as_string();
        const std::string topic = js_trim(row.at("topic").as_string());
        if (!is_date(day) || topic.empty())
            return failure(shown(file) + " の otherSeries の行が不正です");
        if (day <= date) morning.topics.insert(topic);
    }
    if (morning.topics.empty()) return failure(std::string(kNoTopics));
    return morning;
}

struct ComparePaths {
    path root;
    std::string date;
    path topics;
    path current;
    path previous;
    bool is_previous_named = false; // 名指しされた前日の一覧は、無ければ失敗にする
    path other;
    path output;
};

Expected<ComparePaths> read_compare_paths(std::span<const std::string_view> arguments) {
    constexpr std::array<support::CommandOptionView, 7> kOptions{
        {{.name = "--root"},
         {.name = "--date"},
         {.name = "--topics"},
         {.name = "--current", .is_required = false},
         {.name = "--previous", .is_required = false},
         {.name = "--other", .is_required = false},
         {.name = "--output", .is_required = false}}};
    const auto options = support::read_options(arguments, kOptions);
    if (!options) return Unexpected(options.error());
    std::array<std::string, kOptions.size()> values;
    std::ranges::copy(*options, values.begin());
    const auto& [root, date, topics, current, previous, other, output] = values;
    if (!is_date(date)) return failure("--date は YYYY-MM-DD です");
    const path base = support::path_from_utf8(root);
    const path folder = base / "audience-x";
    const auto path_or = [](const std::string& text, const path& usual) {
        return text.empty() ? usual : support::path_from_utf8(text);
    };
    return ComparePaths{.root = base,
                        .date = date,
                        .topics = support::path_from_utf8(topics),
                        .current = path_or(current, folder / (date + ".json")),
                        .previous = path_or(previous, folder / (date_after(date, -1) + ".json")),
                        .is_previous_named = !previous.empty(),
                        .other = path_or(other, base),
                        .output = path_or(output, folder / ("transition-" + date + ".json"))};
}

Expected<std::vector<AudienceTopic>> read_audience_file(const path& file, std::string_view date,
                                                        const ReviewedTopics& reviewed) {
    const Expected<Json> written = read_json(file);
    if (!written) return Unexpected(written.error());
    return read_audience_topics(*written, date, reviewed);
}

std::string relative_name(const path& file, const path& root) {
    std::string name = support::utf8_from_path(
        std::filesystem::absolute(file).lexically_normal().lexically_relative(
            std::filesystem::absolute(root).lexically_normal()));
    std::ranges::replace(name, '\\', '/');
    return name;
}

Json moves_json(const std::vector<AudienceMove>& moves) {
    Json list = Json::array();
    for (const AudienceMove& move : moves) {
        list.push_back(Json::object({{"audience", move.audience},
                                     {"topic", move.summary},
                                     {"movement", move.movement},
                                     {"note", move.note}}));
    }
    return list;
}

std::string counts_text(const std::vector<AudienceMove>& moves) {
    std::string text = std::to_string(moves.size());
    for (const std::string_view movement : kMovements)
        text += std::format(" {}={}", movement,
                            std::ranges::count(moves, movement, &AudienceMove::movement));
    return text + "\n";
}

Expected<std::string> write_comparison(std::span<const std::string_view> arguments,
                                       support::UtcTime now) {
    const Expected<ComparePaths> paths = read_compare_paths(arguments);
    if (!paths) return Unexpected(paths.error());
    const Expected<Json> topics = read_json(paths->topics);
    if (!topics) return Unexpected(topics.error());
    const Expected<ReviewedTopics> reviewed = read_reviewed_topics(*topics);
    if (!reviewed) return Unexpected(reviewed.error());

    std::vector<path> files;
    AudienceComparison comparison;
    comparison.date = paths->date;
    if (paths->is_previous_named || std::filesystem::exists(paths->previous)) {
        auto yesterday =
            read_audience_file(paths->previous, date_after(paths->date, -1), *reviewed);
        if (!yesterday) return Unexpected(yesterday.error());
        comparison.yesterday = std::move(yesterday).value();
        files.push_back(paths->previous);
    }
    auto today = read_audience_file(paths->current, paths->date, *reviewed);
    if (!today) return Unexpected(today.error());
    comparison.today = std::move(today).value();
    files.push_back(paths->current);
    Expected<MorningTopics> morning = std::filesystem::is_directory(paths->other)
                                          ? topics_in_reports(paths->other, paths->date)
                                          : topics_in_series(paths->other, paths->date);
    if (!morning) return Unexpected(morning.error());
    comparison.morning_topics = morning->topics;
    std::ranges::copy(morning->files, std::back_inserter(files));

    const std::vector<AudienceMove> moves = compare_audiences(comparison, *reviewed);
    Json names = Json::array();
    for (const path& file : files) names.push_back(relative_name(file, paths->root));
    const Json result = Json::object(
        {{"generatedAt", support::iso_text(now)},
         {"comparedFiles", names},
         {"scope",
          "収集日の一覧への掲載有無を比較。収集期間の長さは日によって異なる。別系列は見出し"
          "完全一致のみ参照。"},
         {"items", moves_json(moves)}});
    if (has_unsafe_text(result.dump()))
        return failure("比較の結果に、出してはいけない文字列があるので、書き出しません");
    if (!support::create_file(paths->output, file_text(result)))
        return failure(shown(paths->output) + " がもうあるか、書けません");
    return counts_text(moves);
}

} // namespace

bool is_morning_command(std::string_view name) {
    return name == "morning-report" || name == "morning-summary" || name == "audience-compare";
}

Expected<std::string> run_morning_command(std::string_view name,
                                          std::span<const std::string_view> arguments,
                                          const path& data_dir, support::UtcTime now) {
    if (name == "morning-report") return write_morning_report(arguments, data_dir, now);
    if (name == "morning-summary") return write_summary(arguments);
    if (name == "audience-compare") return write_comparison(arguments, now);
    return failure("unknown command: " + std::string(name));
}

} // namespace tendentia::morning
