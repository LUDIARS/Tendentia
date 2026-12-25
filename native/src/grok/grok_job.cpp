// Domain: trend-analysis
#include "grok/grok_job.h"

#include <portus/crypto.hpp>
#include <portus/text.hpp>
#include <portus/web/text/utf8.hpp>

#include <algorithm>
#include <array>
#include <cstddef>

namespace tendentia::grok {
namespace {

struct JobNamesView {
    std::string_view id;
    std::string_view call_name;
};
constexpr std::array<JobNamesView, 8> kJobs{{
    {.id = "T-1", .call_name = "grok-trend-daily"},
    {.id = "T-2", .call_name = "grok-trend-audience-daily"},
    {.id = "T-3", .call_name = "grok-trend-calendar"},
    {.id = "T-4", .call_name = "grok-trend-profile-words"},
    {.id = "T-5", .call_name = "grok-trend-cause-samples"},
    {.id = "T-6", .call_name = "grok-trend-context"},
    {.id = "T-7", .call_name = "grok-trend-population"},
    {.id = "T-8", .call_name = "grok-trend-miss-review"},
}};

const JobNamesView& names_of(Job job) { return kJobs.at(static_cast<std::size_t>(job)); }

// 話題の言葉など、長さも文字も決まっていないものは、要約した値にする
std::string subject_text(const std::string& subject) {
    constexpr std::size_t kMaxLength = 64;
    const bool is_plain = subject.size() <= kMaxLength && std::ranges::all_of(subject, [](char c) {
                              return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                     (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
                          });
    return is_plain ? subject : portus::hex(portus::sha256(subject));
}

// 同じ印で入力だけを変えると、Concordia
// は前に頼んだ結果を返す。取り違えないように、入力も印に入れる
std::string inputs_text(const JobRequest& request) {
    constexpr std::size_t kLength = 12;
    portus::Json written = portus::Json::object({});
    for (const auto& [name, value] : request.inputs) written.set(name, value);
    return portus::hex(portus::sha256(written.dump())).substr(0, kLength);
}

} // namespace

std::string_view job_id(Job job) { return names_of(job).id; }

std::string_view call_name(Job job) { return names_of(job).call_name; }

std::string request_key(const JobRequest& request, int attempt) {
    std::string key = "tendentia:" + std::string(job_id(request.job)) + ":";
    if (!request.subject.empty()) key += subject_text(request.subject) + ":";
    key += request.date + ":";
    if (!request.inputs.empty()) key += inputs_text(request) + ":";
    return key + std::to_string(attempt);
}

std::string input_text(std::string_view text) {
    constexpr std::size_t kMaxLength = 2'000;
    constexpr char32_t kFirstPrintable = 0x20;
    constexpr char32_t kDelete = 0x7F;
    constexpr char32_t kLineSeparator = 0x2028;
    constexpr char32_t kParagraphSeparator = 0x2029;
    constexpr char32_t kFirstSupplementary = 0x10000;
    const std::string valid = portus::utf8_decode_lossy(text);
    std::string cleaned;
    std::size_t length = 0;
    for (std::size_t at = 0; at < valid.size();) {
        const auto [c, bytes] = portus::web::js::char_at(valid, at);
        at += bytes;
        length += c >= kFirstSupplementary ? 2 : 1;
        if (length > kMaxLength) break;
        const bool is_control =
            c < kFirstPrintable || c == kDelete || c == kLineSeparator || c == kParagraphSeparator;
        portus::web::js::append_utf8(cleaned, is_control ? U' ' : c);
    }
    return cleaned;
}

} // namespace tendentia::grok
