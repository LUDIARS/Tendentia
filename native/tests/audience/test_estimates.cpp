// Domain: trend-analysis
// 答えを決めた作り物の人たちから標本を取り、式の幅に答えが入るかを確かめる
#include "audience/age_mix.h"
#include "audience/draws.h"
#include "audience/head_count.h"
#include "audience/reach.h"
#include "audience/x_users.h"
#include "testing.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <numeric>
#include <random>
#include <vector>

namespace {

using namespace tendentia::audience;
using tendentia::trend::Genre;

double uniform(std::mt19937& random) { return static_cast<double>(random()) / 4294967296.0; }

std::size_t pick(std::mt19937& random, const ByAge<double>& weights) {
    double left = uniform(random) * std::accumulate(weights.begin(), weights.end(), 0.0);
    for (std::size_t i = 0; i + 1 < kAgeBandCount; ++i) {
        if (left < weights.at(i)) return i;
        left -= weights.at(i);
    }
    return kAgeBandCount - 1;
}

// 若い人ほど、プロフィールに年代を書く
constexpr ByAge<double> kWritesAge{0.40, 0.25, 0.12, 0.08, 0.06, 0.04, 0.02};

AgeCounts sample_of(std::mt19937& random, const ByAge<double>& people, int size) {
    AgeCounts counts{};
    for (int i = 0; i < size; ++i) {
        const std::size_t age = pick(random, people);
        if (uniform(random) < kWritesAge.at(age)) ++counts.at(age);
    }
    return counts;
}

ByAge<double> scaled(const ByAge<double>& users, const ByAge<double>& lift) {
    ByAge<double> people{};
    for (std::size_t i = 0; i < kAgeBandCount; ++i) people.at(i) = users.at(i) * lift.at(i);
    const double total = std::accumulate(people.begin(), people.end(), 0.0);
    for (double& one : people) one /= total;
    return people;
}

bool is_close(double a, double b, double tolerance) { return std::abs(a - b) <= tolerance; }

} // namespace

TENDENTIA_TEST("引き直し: 平均と幅が、式で分かる値に近い") {
    Draws draws;
    double normal = 0;
    double gamma = 0;
    double small_gamma = 0;
    constexpr int kTimes = 20'000;
    for (int i = 0; i < kTimes; ++i) {
        normal += draws.normal();
        gamma += draws.gamma(7.5);
        small_gamma += draws.gamma(0.5);
    }
    TENDENTIA_CHECK(is_close(normal / kTimes, 0, 0.03));
    TENDENTIA_CHECK(is_close(gamma / kTimes, 7.5, 0.1));
    TENDENTIA_CHECK(is_close(small_gamma / kTimes, 0.5, 0.03));
    std::vector<double> steps(101);
    std::iota(steps.begin(), steps.end(), 0.0);
    const Range range = range_of(50, steps);
    TENDENTIA_CHECK(range.low == 5 && range.high == 95 && range.value == 50);
}

TENDENTIA_TEST("年代の構成: 若い人ほど年代を書いても、本当の構成が幅に入る") {
    std::mt19937 random(20261225);
    const ByAge<double> users = x_users();
    const ByAge<double> truth = scaled(users, {0.5, 2.0, 1.5, 1.0, 0.5, 0.3, 0.2});
    int inside = 0;
    int all = 0;
    constexpr int kTrials = 60;
    for (int trial = 0; trial < kTrials; ++trial) {
        const auto mix = age_mix(sample_of(random, truth, 500), sample_of(random, users, 2'000));
        TENDENTIA_CHECK(mix.has_value());
        double total = 0;
        for (std::size_t i = 0; i < kAgeBandCount; ++i) {
            const Range& share = mix->share.at(i);
            inside += share.low <= truth.at(i) && truth.at(i) <= share.high ? 1 : 0;
            total += share.value;
            ++all;
        }
        TENDENTIA_CHECK(is_close(total, 1, 1e-9));
    }
    TENDENTIA_CHECK(inside >= all * 85 / 100);
}

TENDENTIA_TEST("年代の構成: 書いた人が 30 人に足りなければ出さず、足りないものを書く") {
    const AgeCounts enough{10, 10, 10, 0, 0, 0, 0};
    const AgeCounts few{10, 10, 9, 0, 0, 0, 0};
    TENDENTIA_CHECK_TEXT(age_mix(few, enough).error().message,
                         "年代を書いた人が 29 人で、30 人に足りない");
    TENDENTIA_CHECK_TEXT(age_mix(enough, few).error().message,
                         "ふだんの標本で年代を書いた人が 29 人で、30 人に足りない");
    TENDENTIA_CHECK(age_mix(enough, enough).has_value());
}

TENDENTIA_TEST("年代の構成: 見込みが 1 人に満たない年代では、0 件でも偏りを言わず幅を広く出す") {
    const auto mix = age_mix({0, 40, 0, 0, 0, 0, 0}, {0, 100, 0, 100, 0, 0, 0});
    TENDENTIA_CHECK(mix && is_close(mix->lift.at(1).value, 2, 0.1));
    TENDENTIA_CHECK(mix->lift.at(3).high < 0.2);              // 20 人を見込んで 0 人だった
    TENDENTIA_CHECK(is_close(mix->lift.at(6).value, 1, 0.2)); // ふだんから、だれも書かない
    TENDENTIA_CHECK(mix->lift.at(6).low < 0.1 && mix->lift.at(6).high > 2);
}

TENDENTIA_TEST("年代の構成: 話題の差が分からないときは、X を使う人の構成になる") {
    const ByAge<Range> usual = usual_mix();
    constexpr ByAge<double> kExpected{0.096, 0.212, 0.199, 0.20, 0.169, 0.084, 0.040};
    for (std::size_t i = 0; i < kAgeBandCount; ++i) {
        TENDENTIA_CHECK(is_close(usual.at(i).value, kExpected.at(i), 0.01));
        TENDENTIA_CHECK(usual.at(i).low < usual.at(i).value &&
                        usual.at(i).value < usual.at(i).high);
    }
}

TENDENTIA_TEST("グループ: 2 倍いれば 2 倍と出る。10 人に足りなければ出さない") {
    const auto lift =
        group_lift({.members = 60, .profiles = 300}, {.members = 100, .profiles = 1'000});
    TENDENTIA_CHECK(lift && is_close(lift->value, 2, 0.05) && lift->low > 1.4 && lift->high < 2.8);
    TENDENTIA_CHECK(
        !group_lift({.members = 9, .profiles = 300}, {.members = 100, .profiles = 900}));
    TENDENTIA_CHECK(!group_lift({.members = 60, .profiles = 300}, {.members = 9, .profiles = 900}));
}

TENDENTIA_TEST("刺さりうる人: 人口、利用率、趣味の割合を掛けた数になる") {
    const Reach* reach = reach_of(Genre::Game);
    TENDENTIA_CHECK(reach != nullptr && reach->hobby == Hobby::Game);
    // 20代: 12,800,000 人 × 73.4% × 70.0%
    TENDENTIA_CHECK(is_close(reach->by_age.at(1).value, 12'800'000 * 0.734 * 0.700, 20'000));
    double total = 0;
    for (const Range& age : reach->by_age) total += age.value;
    TENDENTIA_CHECK(is_close(total, reach->people.value, 1));
    TENDENTIA_CHECK(reach->people.low < reach->people.value * 0.9 &&
                    reach->people.high > reach->people.value * 1.1);
    TENDENTIA_CHECK(confidence_of(reach->people, 1) == Confidence::Middle);
    TENDENTIA_CHECK(reach_of(Genre::Stock) == nullptr);
}

TENDENTIA_TEST("声を出した人: よく書く人がいても、本当の人数が幅に入る") {
    std::mt19937 random(7);
    int inside = 0;
    constexpr int kTrials = 100;
    constexpr int kPeople = 3'000;
    for (int trial = 0; trial < kTrials; ++trial) {
        std::vector<int> posts;
        for (int person = 0; person < kPeople; ++person) {
            const int times = 1 + static_cast<int>(-std::log(uniform(random) + 1e-9));
            posts.insert(posts.end(), static_cast<std::size_t>(times), person);
        }
        std::map<int, std::int64_t> by_author;
        for (int i = 0; i < 100; ++i) {
            const double place = uniform(random) * static_cast<double>(posts.size());
            ++by_author[posts.at(static_cast<std::size_t>(place))];
        }
        SampleAuthors sample{
            .posts = 100, .authors = std::ssize(by_author), .same_author_pairs = 0};
        for (const auto& [author, count] : by_author)
            sample.same_author_pairs += count * (count - 1) / 2;
        const auto speaking = people_speaking(std::ssize(posts), sample);
        TENDENTIA_CHECK(speaking.has_value());
        inside += speaking->low <= kPeople && kPeople <= speaking->high ? 1 : 0;
    }
    TENDENTIA_CHECK(inside >= kTrials * 85 / 100);
}

TENDENTIA_TEST("声を出した人と目にした人: 足りなければ出さない") {
    TENDENTIA_CHECK_TEXT(people_speaking(1'000, {.posts = 29, .authors = 29}).error().message,
                         "標本の投稿が 29 件で、30 件に足りない");
    const Range speaking{.value = 1'000, .low = 800, .high = 1'200};
    TENDENTIA_CHECK_TEXT(people_seeing(speaking, {}).error().message,
                         "見た人のうち声を出す人の割合が、まだ分からない");
    const std::array<SpeakingRate, 2> rates{{{.low = 0.01, .high = 0.02, .source = "調査 A"},
                                             {.low = 0.015, .high = 0.04, .source = "調査 B"}}};
    const auto seeing = people_seeing(speaking, rates);
    TENDENTIA_CHECK(seeing && is_close(seeing->low, 20'000, 1) &&
                    is_close(seeing->high, 120'000, 1));
    TENDENTIA_CHECK(is_close(seeing->value, 50'000, 1));
    TENDENTIA_CHECK(confidence_of(*seeing, 2) == Confidence::Middle);
    TENDENTIA_CHECK(confidence_of({.value = 2, .low = 1, .high = 3}, 2) == Confidence::High);
    TENDENTIA_CHECK(confidence_of({.value = 2, .low = 1, .high = 11}, 2) == Confidence::Low);
}
