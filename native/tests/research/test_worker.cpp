// Domain: trend-analysis
// 本物の Claude も Grok も動かさない。Claude
// の代わりに、決まった答えを書くだけの小さなスクリプトを起こす
#include "analysis/analysis_store.h"
#include "analysis/analysis_worker.h"
#include "analysis/cause_store.h"
#include "research/claude_writer.h"
#include "research/research_worker.h"
#include "support/path_text.h"
#include "testing.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>

namespace {

using namespace std::chrono_literals;
using namespace tendentia;
using namespace tendentia::research;

class FixedWriter final : public ContextWriter {
public:
    support::Expected<std::string> write(const std::string&, const std::string&) override {
        return std::string(R"({"sentences":[{"text":"続編が発表された","evidence":[1]}]})");
    }
};

#ifndef _WIN32
std::string fake_claude(const std::filesystem::path& folder, const char* body) {
    const std::filesystem::path path = folder / "claude-fake.sh";
    std::ofstream(path, std::ios::binary) << "#!/bin/sh\n" << body;
    std::filesystem::permissions(path, std::filesystem::perms::owner_all);
    return support::utf8_from_path(path);
}

support::Expected<std::string> ask(const std::filesystem::path& folder, const char* body,
                                   bool is_cancelled = false) {
    ClaudeWriter writer({.work_dir = folder / "empty", .command = fake_claude(folder, body)},
                        std::make_shared<const std::atomic<bool>>(is_cancelled));
    return writer.write("書き方", "材料");
}
#endif

} // namespace

TENDENTIA_TEST("Claude: 道具も設定も渡さず、Tendentia の合言葉と鍵を子の環境に入れない") {
    const std::vector<std::string> arguments = claude_arguments("書き方", "sonnet");
    const auto value_of = [&](const char* name) {
        const auto found = std::ranges::find(arguments, name);
        return found == arguments.end() ? std::string("(無い)") : *std::next(found);
    };
    TENDENTIA_CHECK(arguments.front() == "-p");
    TENDENTIA_CHECK_TEXT(value_of("--tools"), "");
    TENDENTIA_CHECK_TEXT(value_of("--setting-sources"), "");
    TENDENTIA_CHECK(std::ranges::contains(arguments, "--strict-mcp-config"));
    const Variables kept = variables_for_claude({{"PATH", "/bin"},
                                                 {"CONCORDIA_TENDENTIA_TOKEN", "x"},
                                                 {"SOME_API_KEY", "x"},
                                                 {"CLAUDE_CONFIG_DIR", "/c"},
                                                 {"Db_Password", "x"}});
    TENDENTIA_CHECK(kept == Variables({{"PATH", "/bin"}, {"CLAUDE_CONFIG_DIR", "/c"}}));
}

#ifndef _WIN32
TENDENTIA_TEST("Claude: 材料を標準入力で渡し、答えの文を受け取る。失敗は短い理由にする") {
    const testing::TempFolder folder;
    TENDENTIA_CHECK_TEXT(ask(folder.path(), "cat; echo ' 済み'").value(), "材料 済み\n");
    TENDENTIA_CHECK_TEXT(ask(folder.path(), "echo /secret/path >&2; exit 3").error().message,
                         "Claude が失敗しました (終了コード 3)");
    TENDENTIA_CHECK_TEXT(ask(folder.path(), "sleep 30", true).error().message, "止められました");
}
#endif

TENDENTIA_TEST("Claude: CLI が無ければ、置き場所を書かずに理由を返す") {
    const testing::TempFolder folder;
    ClaudeWriter writer({.work_dir = folder.path() / "empty", .command = "no-such-claude-cli"},
                        std::make_shared<const std::atomic<bool>>(false));
    TENDENTIA_CHECK_TEXT(writer.write("書き方", "材料").error().message,
                         "Claude の CLI が見つからないか、使える形ではありません");
}

TENDENTIA_TEST(
    "仕事のスレッド: 設定を入れると文を書いて知らせ、画面の状態に出る。止めるとすぐ終わる") {
    const testing::TempFolder folder;
    const support::UtcTime now = support::time_from_iso("2026-12-25T01:00:00.000Z").value();
    const analysis::TrendDay day = analysis::day_from_text("2026-12-25").value();
    std::shared_ptr<const analysis::Outlook> outlook;
    {
        lapilli::sqlite::Database analysis = analysis::open_analysis_database(folder.path());
        const std::vector<analysis::RecordedTopic> topics{
            {.topic = {.key = "星空ロボ", .title = "星空ロボ", .source_ids = {}, .amounts = {}},
             .first_day = day,
             .is_start_known = true,
             .momentum = analysis::Momentum::New}};
        analysis::TopicCause cause;
        cause.topic_key = "星空ロボ";
        cause.cause.started_at = now - 24h;
        cause.cause.evidence = {{.text = "星空ロボの続編が発表された",
                                 .site = "s",
                                 .site_name = "架空新聞",
                                 .genre = trend::Genre::General,
                                 .at = now - 24h}};
        analysis::record_day(analysis, day, now - 2h, topics);
        analysis::record_causes(analysis, day, std::vector{cause});
        outlook = std::make_shared<const analysis::Outlook>(*analysis::read_outlook(analysis));
    }
    const ResearchBoard board(folder.path(), "合言葉が無い");
    ResearchSettings settings = default_settings();
    settings.is_writer_enabled = true;
    board.save(settings);
    std::atomic<int> changes = 0;
    {
        const ResearchWorker worker(
            {.data_dir = folder.path(),
             .latest_outlook = [&] { return outlook; },
             .on_change = [&] { ++changes; },
             .report = [](const std::string&) {},
             .make_grok = [](const CancelFlag&) { return nullptr; },
             .make_writer = [](const CancelFlag&) { return std::make_unique<FixedWriter>(); },
             .make_page_reader = [](const CancelFlag&) { return PageReader(); },
             .check_interval = 1ms,
             .clock = [&] { return now; }});
        for (int tries = 0; tries < 2'000 && changes == 0; ++tries)
            std::this_thread::sleep_for(5ms);
    }
    TENDENTIA_CHECK(changes == 1);
    const ResearchState state = board.read(now);
    TENDENTIA_CHECK(state.settings == settings && !state.is_writer_stopped);
    TENDENTIA_CHECK_TEXT(state.grok_problem, "合言葉が無い");
    TENDENTIA_CHECK(state.recent.size() == 1 && state.recent[0].job == kWriterJob);
    TENDENTIA_CHECK_TEXT(state.notes.at("星空ロボ").at(0).text, "続編が発表された");
}
