// Domain: native-foundation
#pragma once
// Node 版を動かして作った見本 (tests/<単位>/golden) を読む
#include <portus/json.hpp>

#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>

namespace tendentia::testing {

// path は native/tests からの相対
[[nodiscard]] std::filesystem::path golden_path(std::string_view path);
// 読めなければ std::runtime_error
[[nodiscard]] portus::Json read_golden(std::string_view path);
// 違う所を、道と両方の値で返す。同じなら空。数は tolerance までの違いを許す
[[nodiscard]] std::string first_difference(const portus::Json& actual, const portus::Json& expected,
                                           double tolerance = 0);

} // namespace tendentia::testing
