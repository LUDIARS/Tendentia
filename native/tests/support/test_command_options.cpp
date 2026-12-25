// Domain: native-foundation
#include "support/command_options.h"
#include "support/file_text.h"
#include "testing.h"

#include <array>
#include <filesystem>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

using namespace tendentia;

namespace {

constexpr std::array<support::CommandOptionView, 2> kOptions{
    {{.name = "--in"}, {.name = "--out", .is_required = false}}};

std::string read(const std::vector<std::string_view>& arguments) {
    const auto values = support::read_options(arguments, kOptions);
    return values ? values->front() + "|" + values->back() : values.error().message;
}

} // namespace

TENDENTIA_TEST("引数の順によらず、決めた順に返す") {
    TENDENTIA_CHECK_TEXT(read({"--out", "b", "--in", "a"}), "a|b");
    TENDENTIA_CHECK_TEXT(read({"--in", "a"}), "a|");
}

TENDENTIA_TEST("足りない、2 回ある、知らない引数は、使い方を返す") {
    const std::string usage = "expected arguments: --in [--out]";
    TENDENTIA_CHECK_TEXT(read({}), usage);
    TENDENTIA_CHECK_TEXT(read({"--in"}), usage);
    TENDENTIA_CHECK_TEXT(read({"--in", ""}), usage);
    TENDENTIA_CHECK_TEXT(read({"--in", "a", "--in", "b"}), usage);
    TENDENTIA_CHECK_TEXT(read({"--in", "a", "--other", "b"}), usage);
}

TENDENTIA_TEST("作るときは重ねず、入れ替えるときは前の中身を残さない") {
    const testing::TempFolder folder;
    const std::filesystem::path file = folder.path() / "a.txt";
    TENDENTIA_CHECK(support::create_file(file, "1"));
    TENDENTIA_CHECK(!support::create_file(file, "2"));
    TENDENTIA_CHECK_TEXT(support::read_file(file).value_or(""), "1");
    TENDENTIA_CHECK(support::replace_file(file, "3"));
    TENDENTIA_CHECK_TEXT(support::read_file(file).value_or(""), "3");
    TENDENTIA_CHECK(!support::replace_file(folder.path() / "none" / "b.txt", "4"));
    TENDENTIA_CHECK(std::distance(std::filesystem::directory_iterator(folder.path()), {}) == 1);
}
