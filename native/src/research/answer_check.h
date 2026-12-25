// Domain: trend-analysis
#pragma once
// Grok の答えのうち、使ってよい行だけを選ぶ。決めた欄だけを写し、ほかの欄は捨てる
//   外側の形が違えば全部、1 行だけ違えばその行だけを捨てる。URL の中身を確かめるのは page_proof
#include "grok/grok_job.h"
#include "support/expected.h"

#include <portus/json.hpp>

#include <cstdint>
#include <vector>

namespace tendentia::research {

struct CheckedAnswer {
    std::vector<portus::Json> rows;
    std::int64_t dropped = 0;
};

[[nodiscard]] support::Expected<CheckedAnswer> check_answer(grok::Job job,
                                                            const portus::Json& answer);

} // namespace tendentia::research
