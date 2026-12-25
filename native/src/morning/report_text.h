// Domain: trend-analysis
#pragma once
// 朝の報告の文を、1 文字ずつ調べるための道具。長さは JavaScript と同じ数え方 (UTF-16 の単位)
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::morning {

[[nodiscard]] std::u32string code_points(std::string_view text);
[[nodiscard]] std::string utf8(std::u32string_view text);
[[nodiscard]] std::size_t js_length(std::string_view text);
[[nodiscard]] bool is_js_space(char32_t code_point); // 正規表現の \s
[[nodiscard]] std::string js_trim(std::string_view text);
// 長ければ切って、最後を「…」にする。units は「…」を含む長さ
[[nodiscard]] std::string clipped(std::string_view text, std::size_t units);
[[nodiscard]] std::string joined(const std::vector<std::string>& words, std::string_view separator);

[[nodiscard]] constexpr bool is_digit(char32_t letter) { return letter >= U'0' && letter <= U'9'; }
[[nodiscard]] constexpr bool is_latin(char32_t letter) {
    return (letter >= U'a' && letter <= U'z') || (letter >= U'A' && letter <= U'Z');
}

} // namespace tendentia::morning
