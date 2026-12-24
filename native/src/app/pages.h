// Domain: service-runtime
#pragma once
// 画面のファイル。決まった名前だけを返し、ほかのパスには index.html を返す
// (パスからファイル名を作らない)
#include <portus/http.hpp>

#include <filesystem>
#include <string_view>

namespace tendentia::app {

[[nodiscard]] portus::Reply page_reply(const std::filesystem::path& web_dir, std::string_view path);

} // namespace tendentia::app
