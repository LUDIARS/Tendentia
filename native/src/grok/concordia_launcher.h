// Domain: trend-analysis
#pragma once
// 同じ PC の Concordia に、Grok の委託を頼む
#include "grok/job_launcher.h"
#include "support/environment.h"
#include "support/expected.h"

#include <atomic>
#include <memory>
#include <optional>
#include <string>

namespace tendentia::grok {

struct ConcordiaAccess {
    std::string url;          // "http://127.0.0.1:11111"
    std::string caller_token; // Tendentia からの要求だと示す合言葉。ログにも画面にも出さない
};
// 足りなければ、画面に出す理由を失敗として返す。そのときは Grok の仕事だけを止め、ほかは動かす
[[nodiscard]] support::Expected<ConcordiaAccess> read_concordia_access(
    const support::EnvironmentLookup& environment);

// Thread-safety: thread-safe
class ConcordiaLauncher final : public GrokJobLauncher {
public:
    ConcordiaLauncher(ConcordiaAccess access, std::shared_ptr<const std::atomic<bool>> cancel);

    [[nodiscard]] support::Expected<RunStatus> launch(const LaunchRequest& request) override;
    [[nodiscard]] support::Expected<std::optional<support::UtcTime>> started_at(
        const std::string& request_key) override;
    void close(const std::string& request_key) override;

private:
    struct Answer {
        int status = 0;
        portus::Json body;
    };
    // body が null なら GET
    [[nodiscard]] support::Expected<Answer> send(const std::string& target,
                                                 const portus::Json& body) const;

    ConcordiaAccess access_;
    std::shared_ptr<const std::atomic<bool>> cancel_;
};

} // namespace tendentia::grok
