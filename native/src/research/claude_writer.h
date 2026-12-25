// Domain: trend-analysis
#pragma once
// 同じ PC の Claude (契約でログイン済みの CLI)
// に文を書いてもらう。道具も、設定も、前の会話も渡さない
//   API の鍵は使わず、別の契約へ自動で切り替えない
#include "research/context_note.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tendentia::research {

struct ClaudeOptions {
    std::filesystem::path work_dir; // 何も無いフォルダ。無ければ作る
    std::string command = "claude";
    std::string model = "sonnet"; // 役の名前。本当のモデルは、Concordia の表か CLI が決める
    std::chrono::milliseconds answer_within{180'000};
};

// Thread-safety: thread-compatible (cancel は、ほかのスレッドが立てる)
class ClaudeWriter final : public ContextWriter {
public:
    ClaudeWriter(ClaudeOptions options, std::shared_ptr<const std::atomic<bool>> cancel);

    [[nodiscard]] support::Expected<std::string> write(const std::string& instructions,
                                                       const std::string& material) override;

private:
    ClaudeOptions options_;
    std::shared_ptr<const std::atomic<bool>> cancel_;
};

[[nodiscard]] std::vector<std::string> claude_arguments(const std::string& instructions,
                                                        const std::string& model);
// 子に渡す環境変数。Tendentia の合言葉や鍵を除く。Claude 自身のログインに要るものは残す
using Variables = std::vector<std::pair<std::string, std::string>>;
[[nodiscard]] Variables variables_for_claude(const Variables& all);

} // namespace tendentia::research
