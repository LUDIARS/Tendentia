// Domain: trend-analysis
#pragma once
// 推定した値と、その幅。幅は、入力の幅から引き直した 5〜95% の範囲
namespace tendentia::audience {

struct Range {
    double value = 0;
    double low = 0;
    double high = 0;
};

} // namespace tendentia::audience
