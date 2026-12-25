// Domain: native-foundation
#pragma once
// 外から来た JSON の 1 行を、形と長さを確かめながら読む
#include "support/expected.h"

#include <portus/json.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tendentia::support {

// 項目を順に読み、1 つでも形が違えば is_valid() が false になる。row より長く生かさない
class JsonRowReader {
public:
    explicit JsonRowReader(const portus::Json& row) : row_(row), is_valid_(row.is_object()) {}

    // JavaScript の数で正しく表せる範囲の整数だけを通す
    std::int64_t integer(const char* name, std::int64_t min = 0);
    // 長さは、Node 版と同じく UTF-16 で数える
    std::string text(const char* name, std::size_t max_length);
    std::optional<std::string> nullable_text(const char* name, std::size_t max_length);
    bool require(bool condition);
    [[nodiscard]] bool is_valid() const { return is_valid_; }

private:
    const portus::Json& row_;
    bool is_valid_;
};

// owner の配列 name を 1 行ずつ read(JsonRowReader&) で読む
template <class Row, class Read>
Expected<std::vector<Row>> read_json_rows(const portus::Json& owner, const char* name, Read read) {
    const portus::Json& rows = owner.at(name);
    if (!rows.is_array()) return failure(std::string(name) + " が配列ではありません");
    std::vector<Row> result;
    result.reserve(rows.items().size());
    for (const portus::Json& written : rows.items()) {
        JsonRowReader reader(written);
        Row row = read(reader);
        if (!reader.is_valid()) {
            return failure(std::string(name) + "[" + std::to_string(result.size()) +
                           "] の形が不正です");
        }
        result.push_back(std::move(row));
    }
    return result;
}

} // namespace tendentia::support
