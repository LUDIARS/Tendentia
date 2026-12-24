// Domain: service-runtime
#include "login/pending_logins.h"

#include "login/cernere_client.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <utility>

namespace tendentia::login {

class PendingLogins::Attempt {
public:
    std::string nonce;
    std::string state;
    std::string challenge;
    support::UtcTime expires_at;
    bool is_taken = false;
    std::function<void()> close;
};

PendingLogins::PendingLogins(std::function<support::UtcTime()> clock) : clock_(std::move(clock)) {}

std::optional<PendingLogins::Started> PendingLogins::start(const std::string& previous_owner,
                                                           const std::string& challenge,
                                                           const std::string& state) {
    constexpr std::size_t kMaxAttempts = 1'000;
    constexpr std::chrono::minutes kLifetime{5};
    cancel(previous_owner);
    auto attempt = std::make_shared<Attempt>();
    attempt->nonce = random_token();
    attempt->state = state;
    attempt->challenge = challenge;
    Started started{.owner = random_token(), .nonce = attempt->nonce};
    const std::scoped_lock lock(mutex_);
    const support::UtcTime now = clock_();
    std::erase_if(attempts_, [&](const auto& entry) { return entry.second->expires_at <= now; });
    if (attempts_.size() >= kMaxAttempts) return std::nullopt;
    attempt->expires_at = now + kLifetime;
    attempts_.emplace(started.owner, std::move(attempt));
    return started;
}

std::shared_ptr<const PendingLogins::Attempt> PendingLogins::take(const std::string& owner,
                                                                  const std::string& nonce,
                                                                  const std::string& state,
                                                                  const std::string& verifier) {
    const std::string challenge = sha256_base64url(verifier);
    const std::scoped_lock lock(mutex_);
    const auto found = attempts_.find(owner);
    if (found == attempts_.end() || found->second->is_taken) return nullptr;
    Attempt& attempt = *found->second;
    if (attempt.expires_at <= clock_() || attempt.nonce != nonce || attempt.state != state ||
        attempt.challenge != challenge) {
        attempts_.erase(found);
        return nullptr;
    }
    attempt.is_taken = true;
    return found->second;
}

bool PendingLogins::is_current(const std::string& owner,
                               const std::shared_ptr<const Attempt>& attempt) const {
    const std::scoped_lock lock(mutex_);
    const auto found = attempts_.find(owner);
    return found != attempts_.end() && found->second == attempt && attempt->expires_at > clock_();
}

bool PendingLogins::finish(const std::string& owner, const std::shared_ptr<const Attempt>& attempt,
                           std::function<void()> close) {
    {
        const std::scoped_lock lock(mutex_);
        const auto found = attempts_.find(owner);
        if (found != attempts_.end() && found->second == attempt &&
            attempt->expires_at > clock_()) {
            found->second->close = std::move(close);
            return true;
        }
    }
    close();
    return false;
}

void PendingLogins::cancel(const std::string& owner) {
    std::function<void()> close;
    {
        const std::scoped_lock lock(mutex_);
        const auto found = attempts_.find(owner);
        if (found == attempts_.end()) return;
        close = std::move(found->second->close);
        attempts_.erase(found);
    }
    if (close) close(); // 通信するので、鍵を放してから呼ぶ
}

void PendingLogins::cancel_nonce(const std::string& nonce) {
    std::optional<std::string> owner;
    {
        const std::scoped_lock lock(mutex_);
        const auto found = std::ranges::find_if(
            attempts_, [&](const auto& entry) { return entry.second->nonce == nonce; });
        if (found != attempts_.end()) owner = found->first;
    }
    if (owner) cancel(*owner);
}

} // namespace tendentia::login
