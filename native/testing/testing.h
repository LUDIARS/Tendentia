// Domain: native-foundation
#pragma once
// 依存を増やさないための、小さなテストの枠
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::testing {

struct Case {
    const char* name;
    void (*run)();
};

[[nodiscard]] std::vector<Case>& cases();
void fail(const char* file, int line, std::string_view what);

struct Registrar {
    Registrar(const char* name, void (*run)()) { cases().push_back({.name = name, .run = run}); }
};

// 重ならない名前の一時フォルダ。破棄で中身ごと消す
class TempFolder {
public:
    TempFolder();
    ~TempFolder();
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

} // namespace tendentia::testing

#define TENDENTIA_TEST_CONCAT_IMPL(a, b) a##b
#define TENDENTIA_TEST_CONCAT(a, b) TENDENTIA_TEST_CONCAT_IMPL(a, b)
#define TENDENTIA_TEST_CASE(function, description)                                                \
    static void function();                                                                       \
    static const tendentia::testing::Registrar TENDENTIA_TEST_CONCAT(function, _reg)(description, \
                                                                                     function);   \
    static void function()
#define TENDENTIA_TEST(description) \
    TENDENTIA_TEST_CASE(TENDENTIA_TEST_CONCAT(test_case_, __LINE__), description)

#define TENDENTIA_CHECK(condition)                                                  \
    do {                                                                            \
        if (!(condition)) tendentia::testing::fail(__FILE__, __LINE__, #condition); \
    } while (false)

// 文字列の比較。違えば両方の値を出す
#define TENDENTIA_CHECK_TEXT(actual, expected)                                              \
    do {                                                                                    \
        const std::string check_actual = (actual);                                          \
        const std::string check_expected = (expected);                                      \
        if (check_actual != check_expected)                                                 \
            tendentia::testing::fail(                                                       \
                __FILE__, __LINE__,                                                         \
                #actual ": got \"" + check_actual + "\", want \"" + check_expected + "\""); \
    } while (false)
