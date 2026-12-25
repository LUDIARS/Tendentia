// Domain: service-runtime
#pragma once
// ログインの途中の試み。ブラウザごとに 1 つで、交換の前に 1 度だけ引き取れる
#include "support/utc_time.h"

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace tendentia::login {

// Thread-safety: thread-safe
class PendingLogins {
public:
    explicit PendingLogins(std::function<support::UtcTime()> clock = support::current_time);

    struct Started {
        std::string owner; // cookie に置く、ブラウザの印
        std::string nonce; // 画面に返す
    };
    // previous_owner の試みは終わらせる。途中の試みが多すぎれば nullopt
    [[nodiscard]] std::optional<Started> start(const std::string& previous_owner,
                                               const std::string& challenge,
                                               const std::string& state);

    class Attempt;
    // 画面が持って来た値を確かめて引き取る。合わなければ、その試みは終わる
    [[nodiscard]] std::shared_ptr<const Attempt> take(const std::string& owner,
                                                      const std::string& nonce,
                                                      const std::string& state,
                                                      const std::string& verifier);
    // 引き取ったあとで、終わらされていないか
    [[nodiscard]] bool is_current(const std::string& owner,
                                  const std::shared_ptr<const Attempt>& attempt) const;
    // 出来上がったログインを試みに結び、あとから取り消されたら close を呼ぶ。もう終わっていれば
    // false
    [[nodiscard]] bool finish(const std::string& owner,
                              const std::shared_ptr<const Attempt>& attempt,
                              std::function<void()> close);
    void cancel(const std::string& owner);
    void cancel_nonce(const std::string& nonce);

private:
    std::function<support::UtcTime()> clock_;
    mutable std::mutex mutex_;
    std::map<std::string, std::shared_ptr<Attempt>> attempts_;
};

} // namespace tendentia::login
