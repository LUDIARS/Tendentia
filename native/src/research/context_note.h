// Domain: trend-analysis
#pragma once
// 証拠から、理由と背景の短い文を書いてもらう。書くのは LLM、使ってよいかを決めるのはこちら
//   証拠の番号の無い文、証拠に無い名前や数字のある文は捨てる
#include "support/expected.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::research {

struct NumberedEvidence {
    int number = 0;
    std::string text;
    std::string site_name;
    std::string time_text; // 日本時間。"12/24 09:00"
};

struct ContextNote {
    std::string text;
    std::vector<int> evidence; // 証拠の番号

    bool operator==(const ContextNote&) const = default;
};

// 道具を持たせず、渡した文だけを読ませて、答えの文字列を受け取る
class ContextWriter {
public:
    ContextWriter() = default;
    ContextWriter(const ContextWriter&) = delete;
    ContextWriter& operator=(const ContextWriter&) = delete;
    virtual ~ContextWriter() = default;

    [[nodiscard]] virtual support::Expected<std::string> write(const std::string& instructions,
                                                               const std::string& material) = 0;
};

[[nodiscard]] const std::string& writer_instructions();
[[nodiscard]] std::string writer_material(std::string_view topic,
                                          std::span<const NumberedEvidence> evidence);
// 通った文だけを返す。答えの形が違えば失敗
[[nodiscard]] support::Expected<std::vector<ContextNote>> read_notes(
    std::string_view answer, std::string_view topic, std::span<const NumberedEvidence> evidence);

} // namespace tendentia::research
