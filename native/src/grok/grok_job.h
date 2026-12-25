// Domain: trend-analysis
#pragma once
// Grok に頼む 8 つの調べもの。指示の本文は Concordia が持ち、ここは名前と入力だけを決める
//   (spec/feature/grok-jobs.md)
#include <portus/json.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tendentia::grok {

enum class Job : std::uint8_t {
    Daily,         // T-1 24 分野の朝の話題
    AudienceDaily, // T-2 層ごとの話題
    Calendar,      // T-3 先 2 週間の予定
    ProfileWords,  // T-4 名乗り方の言葉
    CauseSamples,  // T-5 理由の見本
    Context,       // T-6 話題の理由と背景
    Population,    // T-7 層と母数の手がかり
    MissReview,    // T-8 外れた予測の調べ直し
};

[[nodiscard]] std::string_view job_id(Job job);    // "T-6"
[[nodiscard]] std::string_view call_name(Job job); // Concordia の委託名

struct JobRequest {
    Job job = Job::Context;
    std::string subject; // 同じ日に同じ仕事を 2 つ頼むときの区別 (話題の id など)。無ければ空
    std::string date;    // "2026-12-25"
    std::vector<std::pair<std::string, portus::Json>> inputs; // 委託名ごとに決まった入力
};

// 二重に起こさないための印。attempt は 1 から。Concordia の上限 (200 文字) に収まる
//   仕事、対象、日付、入力が同じなら同じ印になる。入力に今の時刻を入れると、起動し直したあとに続きを受け取れない
[[nodiscard]] std::string request_key(const JobRequest& request, int attempt);
// 入力に入れてよい文字列にする。改行などの制御文字は空白にし、2,000 文字 (UTF-16) で切る
[[nodiscard]] std::string input_text(std::string_view text);

} // namespace tendentia::grok
