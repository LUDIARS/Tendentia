// Domain: service-runtime
#pragma once
// 画面の枠と、web/ にある決まったファイル。知らないパスには枠を返す (パスからファイル名を作らない)
#include <portus/http.hpp>

#include <filesystem>
#include <string_view>

namespace tendentia::app {

[[nodiscard]] portus::Reply page_reply(const std::filesystem::path& web_dir, std::string_view path,
                                       bool can_edit);

} // namespace tendentia::app
