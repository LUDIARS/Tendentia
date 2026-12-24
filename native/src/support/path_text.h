// Domain: native-foundation
#pragma once
// パスと UTF-8 の文字列の行き来。Windows の std::string は ANSI として読まれるので、必ずここを通す
#include <filesystem>
#include <string>
#include <string_view>

namespace tendentia::support {

[[nodiscard]] std::filesystem::path path_from_utf8(std::string_view text);
[[nodiscard]] std::string utf8_from_path(const std::filesystem::path& path);

} // namespace tendentia::support
