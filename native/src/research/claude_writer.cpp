// Domain: trend-analysis
#include "research/claude_writer.h"

#include <lapilli/one_shot.hpp>
#include <lapilli/process.hpp>

#include <portus/text.hpp>
#include <portus/util.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <string_view>
#include <system_error>

namespace tendentia::research {
namespace {

constexpr const char* kNotUsable = "Claude の CLI が見つからないか、使える形ではありません";

bool is_secret_name(std::string_view name) {
    constexpr std::array<std::string_view, 5> kMarks{"token", "secret", "password", "key", "auth"};
    const std::string lower = portus::to_lower(name);
    return !lower.starts_with("claude_") &&
           std::ranges::any_of(kMarks, [&](std::string_view mark) { return lower.contains(mark); });
}

std::string problem_of(const lapilli::process::Result& result) {
    if (result.spawn_error) return kNotUsable;
    if (result.cancelled) return "止められました";
    if (result.timed_out) return "Claude の答えが時間内に来ませんでした";
    if (result.output_overflow) return "Claude の答えが長すぎます";
    return "Claude が失敗しました (終了コード " + std::to_string(result.exit_code) + ")";
}

} // namespace

Variables variables_for_claude(const Variables& all) {
    Variables kept;
    std::ranges::copy_if(all, std::back_inserter(kept),
                         [](const auto& variable) { return !is_secret_name(variable.first); });
    return kept;
}

std::vector<std::string> claude_arguments(const std::string& instructions,
                                          const std::string& model) {
    return {"-p",
            "--output-format",
            "text",
            "--model",
            model,
            "--system-prompt",
            instructions,
            "--tools",
            "",                    // 道具なし
            "--strict-mcp-config", // つないである MCP も使わない
            "--setting-sources",
            "", // 利用者とプロジェクトの設定を読まない
            "--no-session-persistence"};
}

ClaudeWriter::ClaudeWriter(ClaudeOptions options, std::shared_ptr<const std::atomic<bool>> cancel)
    : options_(std::move(options)), cancel_(std::move(cancel)) {}

support::Expected<std::string> ClaudeWriter::write(const std::string& instructions,
                                                   const std::string& material) {
    constexpr std::size_t kMaxAnswer = std::size_t{64} * 1024;
    std::error_code error;
    std::filesystem::create_directories(options_.work_dir, error);
    if (error) return support::failure("Claude の作業フォルダを作れません");
    try {
        lapilli::one_shot::PrepareOptions prepare;
        prepare.policy = lapilli::one_shot::Policy::allow_node_entry;
        prepare.env = variables_for_claude(lapilli::process::current_environment());
        const lapilli::one_shot::Launch launch = lapilli::one_shot::prepare(
            options_.command, claude_arguments(instructions, options_.model), prepare);
        lapilli::one_shot::RunOptions run;
        run.cwd = options_.work_dir;
        run.timeout = options_.answer_within;
        run.max_stdout = kMaxAnswer;
        const lapilli::process::Result result =
            lapilli::one_shot::run(launch, material, run, cancel_.get());
        if (!result.ok()) return support::failure(problem_of(result));
        return portus::utf8_decode_lossy(result.out);
    } catch (const lapilli::one_shot::OneShotError&) { // 文には置き場所が入るので、画面に出さない
        return support::failure(kNotUsable);
    }
}

} // namespace tendentia::research
