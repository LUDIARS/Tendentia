// Domain: service-runtime
#pragma once
// 移行ファイルの読み書き。人ごとの記録が入るので、持ち主だけが読めるファイルにする
#include "support/expected.h"
#include "transfer/data_bundle.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace tendentia::transfer {

// もうあるファイルには書かない。書いた内容の SHA-256 (小文字の 16 進) を返す
[[nodiscard]] support::Expected<std::string> create_bundle_file(const std::filesystem::path& path,
                                                                std::string_view text);

// 通常のファイルであること、大きさ、SHA-256 を確かめてから、中身を解釈する
[[nodiscard]] support::Expected<DataBundle> read_verified_bundle(const std::filesystem::path& path,
                                                                 std::string_view sha256);

} // namespace tendentia::transfer
