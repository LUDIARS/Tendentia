// Domain: native-foundation
#include "golden.h"

#include "support/path_text.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace tendentia::testing {
namespace {

using portus::Json;

std::string describe(const std::string& path, const std::string& actual,
                     const std::string& expected) {
    return path + ": got " + actual + ", want " + expected;
}

std::string compare(const Json& actual, const Json& expected, double tolerance,
                    const std::string& path);

std::string compare_lists(const Json& actual, const Json& expected, double tolerance,
                          const std::string& path) {
    for (std::size_t i = 0; i < std::min(actual.items().size(), expected.items().size()); ++i) {
        std::string found = compare(actual.items()[i], expected.items()[i], tolerance,
                                    path + "[" + std::to_string(i) + "]");
        if (!found.empty()) return found;
    }
    if (actual.items().size() == expected.items().size()) return {};
    return describe(path + ".length", std::to_string(actual.items().size()),
                    std::to_string(expected.items().size()));
}

// 項目の並びも見る (応答の文字列を Node 版と同じにするため)
std::string compare_members(const Json& actual, const Json& expected, double tolerance,
                            const std::string& path) {
    const Json::Object& a = actual.members();
    const Json::Object& b = expected.members();
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        if (a[i].first != b[i].first)
            return describe(path + " の " + std::to_string(i + 1) + " 番目の項目", a[i].first,
                            b[i].first);
        std::string found = compare(a[i].second, b[i].second, tolerance, path + "." + a[i].first);
        if (!found.empty()) return found;
    }
    if (a.size() == b.size()) return {};
    return describe(path + " の項目の数", std::to_string(a.size()), std::to_string(b.size()));
}

std::string compare(const Json& actual, const Json& expected, double tolerance,
                    const std::string& path) {
    if (actual.is_array() && expected.is_array())
        return compare_lists(actual, expected, tolerance, path);
    if (actual.is_object() && expected.is_object())
        return compare_members(actual, expected, tolerance, path);
    if (actual.is_number() && expected.is_number() &&
        std::abs(actual.as_number() - expected.as_number()) <= tolerance) {
        return {};
    }
    return actual == expected ? std::string() : describe(path, actual.dump(), expected.dump());
}

} // namespace

Json read_golden(std::string_view path) {
    const std::filesystem::path file =
        support::path_from_utf8(TENDENTIA_TESTS_DIR) / support::path_from_utf8(path);
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("見本を開けません: " + std::string(path));
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return Json::parse(text);
}

std::string first_difference(const Json& actual, const Json& expected, double tolerance) {
    return compare(actual, expected, tolerance, "$");
}

} // namespace tendentia::testing
