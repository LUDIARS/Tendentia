// Domain: service-runtime
#include "transfer/bundle_file.h"

#include <portus/crypto.hpp>
#include <portus/json.hpp>
#include <portus/text.hpp>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <ios>
#include <system_error>

namespace tendentia::transfer {
namespace {

constexpr std::size_t kSha256HexLength = 64;

std::string sha256_hex(std::string_view bytes) { return portus::hex(portus::sha256(bytes)); }

// 16 進の大文字も受ける
std::string lower_hex(std::string_view text) {
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(), [](char letter) {
        return letter >= 'A' && letter <= 'F' ? static_cast<char>(letter - 'A' + 'a') : letter;
    });
    return lower;
}

bool is_sha256_hex(std::string_view text) {
    return text.size() == kSha256HexLength &&
           text.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

support::Expected<std::string> read_regular_file(const std::filesystem::path& path) {
    std::error_code ignored; // 読めないときは、下の検査で「通常のファイルではない」になる
    const bool is_regular = std::filesystem::symlink_status(path, ignored).type() ==
                            std::filesystem::file_type::regular;
    const std::uintmax_t size = is_regular ? std::filesystem::file_size(path, ignored) : 0;
    if (!is_regular || size > kMaxBundleBytes)
        return support::failure("input is not a regular file within the size limit");
    std::ifstream file(path, std::ios::binary);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    file.read(bytes.data(), std::ssize(bytes));
    if (!file || file.peek() != std::ifstream::traits_type::eof())
        return support::failure("input changed while reading");
    return bytes;
}

} // namespace

support::Expected<std::string> create_bundle_file(const std::filesystem::path& path,
                                                  std::string_view text) {
    std::ofstream file(path, std::ios::binary | std::ios::noreplace);
    if (!file) return support::failure("output already exists or cannot be created");
    using std::filesystem::perms;
    std::error_code error; // 中身を書く前に、持ち主だけのファイルにする
    std::filesystem::permissions(path, perms::owner_read | perms::owner_write, error);
    if (!error) file.write(text.data(), std::ssize(text));
    file.close();
    if (error || !file) {
        std::filesystem::remove(path, error);
        return support::failure("output cannot be written");
    }
    return sha256_hex(text);
}

support::Expected<DataBundle> read_verified_bundle(const std::filesystem::path& path,
                                                   std::string_view sha256) {
    const std::string expected = lower_hex(sha256);
    if (!is_sha256_hex(expected)) return support::failure("--sha256 must be 64 hex digits");
    const support::Expected<std::string> bytes = read_regular_file(path);
    if (!bytes) return support::Unexpected(bytes.error());
    if (sha256_hex(*bytes) != expected) return support::failure("sha256 mismatch");
    const std::string text = portus::utf8_decode_lossy(*bytes); // 先頭の BOM だけは除く
    if (!bytes->ends_with(text)) return support::failure("input is not valid UTF-8");
    try {
        return read_bundle(portus::Json::parse(text));
    } catch (const portus::JsonError& error) {
        return support::failure(std::string("input is not JSON: ") + error.what());
    }
}

} // namespace tendentia::transfer
