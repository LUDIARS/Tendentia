// Domain: native-foundation
#pragma once
#include <filesystem>
#include <optional>
#include <string>

namespace tendentia::support {

// ファイルの中身を全部読む。通常のファイルでない、開けない、読む間に短くなったときは nullopt
[[nodiscard]] std::optional<std::string> read_file(const std::filesystem::path& path);

} // namespace tendentia::support
