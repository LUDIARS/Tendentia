// Domain: native-foundation
#include "support/file_text.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <iterator>
#include <system_error>

namespace tendentia::support {

std::optional<std::string> read_file(const std::filesystem::path& path) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) return std::nullopt;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error) return std::nullopt;
    std::ifstream file(path, std::ios::binary);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    file.read(bytes.data(), std::ssize(bytes));
    if (!file) return std::nullopt;
    return bytes;
}

bool create_file(const std::filesystem::path& path, std::string_view text) {
    std::ofstream file(path, std::ios::binary | std::ios::noreplace);
    if (!file) return false;
    using std::filesystem::perms;
    std::error_code error; // 中身を書く前に、持ち主だけのファイルにする
    std::filesystem::permissions(path, perms::owner_read | perms::owner_write, error);
    if (!error) file.write(text.data(), std::ssize(text));
    file.close();
    if (!error && file) return true;
    std::filesystem::remove(path, error);
    return false;
}

bool replace_file(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::path unfinished = path;
    unfinished += ".tmp";
    std::error_code error;
    std::filesystem::remove(unfinished, error); // 前に途中で止まったときの残り
    if (error || !create_file(unfinished, text)) return false;
    std::filesystem::rename(unfinished, path, error);
    if (!error) return true;
    std::filesystem::remove(unfinished, error);
    return false;
}

} // namespace tendentia::support
