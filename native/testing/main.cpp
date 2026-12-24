// Domain: native-foundation
#include "testing.h"

#include <atomic>
#include <cstdio>
#include <exception>
#include <random>
#include <string>
#include <system_error>

#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
// SQLite の WAL は、共有メモリの見出しを鍵なしで読み書きする。
// 2 つの写しと検査値で書きかけを見分け、中途半端に読んだら読み直す作りになっている。
// SQLite 自身も、この 2 つの関数を TSan の対象から外している (sqlite3.c の SQLITE_NO_TSAN)。
// 関数の中の memcpy は、その印では外れない。
// NOLINTNEXTLINE(bugprone-reserved-identifier): TSan が決めた名前 (§C9.4)
extern "C" const char* __tsan_default_suppressions();
// NOLINTNEXTLINE(bugprone-reserved-identifier): TSan が決めた名前 (§C9.4)
extern "C" const char* __tsan_default_suppressions() {
    return "race:walIndexTryHdr\nrace:walIndexWriteHdr\n";
}
#endif
#endif

namespace tendentia::testing {
namespace {

std::atomic<int> failures{0};

std::string unique_name() {
    static std::atomic<unsigned> counter{0};
    static const unsigned long long seed = [] {
        std::random_device device;
        return (static_cast<unsigned long long>(device()) << 32U) ^ device();
    }();
    return "tendentia-test-" + std::to_string(seed) + "-" + std::to_string(counter.fetch_add(1));
}

} // namespace

std::vector<Case>& cases() {
    static std::vector<Case> list;
    return list;
}

void fail(const char* file, int line, std::string_view what) {
    ++failures;
    std::fprintf(stderr, "    FAILED %s:%d  %s\n", file, line, std::string(what).c_str());
}

TempFolder::TempFolder() : path_(std::filesystem::temp_directory_path() / unique_name()) {
    std::filesystem::create_directories(path_);
}

TempFolder::~TempFolder() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
}

} // namespace tendentia::testing

int main() {
    using namespace tendentia::testing;
    int failed = 0;
    for (const Case& test : cases()) {
        const int before = failures.load();
        try {
            test.run();
        } catch (const std::exception& error) {
            fail(__FILE__, __LINE__, std::string("unexpected exception: ") + error.what());
        }
        const bool passed = failures.load() == before;
        std::printf("%s %s\n", passed ? "ok  " : "FAIL", test.name);
        if (!passed) ++failed;
    }
    std::printf("%zu tests, %d failed\n", cases().size(), failed);
    return failed == 0 && !cases().empty() ? 0 : 1;
}
