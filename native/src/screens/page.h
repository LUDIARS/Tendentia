// Domain: trend-crawler
#pragma once
// 画面の枠。中身は web/app.js が /screen/* から取って差し込む
#include <portus/markup.hpp>

#include <optional>
#include <string>

namespace tendentia::screens {

[[nodiscard]] portus::markup::Html page(bool can_edit);

struct AccountView {
    std::string cernere_url;              // ブラウザが開く Cernere
    std::optional<std::string> user_name; // ログインしている人。無ければログインのボタンを出す
};
[[nodiscard]] portus::markup::Html account(const AccountView& view);

} // namespace tendentia::screens
