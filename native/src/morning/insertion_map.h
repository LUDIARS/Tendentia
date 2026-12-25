// Domain: trend-analysis
#pragma once
// 入れた順に並ぶ表。集計の並びを、毎回同じにするために使う
#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::morning {

template <class Value>
class InsertionMap {
public:
    struct Item {
        std::string key;
        Value value{};
    };

    // 無ければ、空の値を終わりに足す
    [[nodiscard]] Value& at_or_new(std::string_view key) {
        const auto [place, is_new] = index_.try_emplace(std::string(key), items_.size());
        if (is_new) items_.push_back({.key = std::string(key), .value = Value{}});
        return items_[place->second].value;
    }
    [[nodiscard]] const Value* find(std::string_view key) const {
        const auto place = index_.find(key);
        return place == index_.end() ? nullptr : &items_[place->second].value;
    }
    [[nodiscard]] const std::vector<Item>& items() const { return items_; }

private:
    std::vector<Item> items_;
    std::map<std::string, std::size_t, std::less<>> index_;
};

} // namespace tendentia::morning
