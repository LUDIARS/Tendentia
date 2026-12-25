// Domain: native-foundation
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace tendentia::support {

// ファイルの中身を全部読む。通常のファイルでない、開けない、読む間に短くなったときは nullopt
[[nodiscard]] std::optional<std::string> read_file(const std::filesystem::path& path);

// 新しいファイルを、持ち主だけが読めるように作る。もうあるか、書けなければ false で、何も残さない
[[nodiscard]] bool create_file(const std::filesystem::path& path, std::string_view text);
// 書き終えてから入れ替えるので、途中のものは見えない。書けなければ false で、前の中身が残る
[[nodiscard]] bool replace_file(const std::filesystem::path& path, std::string_view text);

} // namespace tendentia::support
