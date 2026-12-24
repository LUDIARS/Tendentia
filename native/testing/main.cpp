// Domain: native-foundation
#include "testing.h"

#include <atomic>
#include <cstdio>
#include <exception>
#include <random>
#include <string>
#include <system_error>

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
