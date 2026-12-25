// Domain: service-runtime
#include "login/sessions.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace tendentia::login {

Sessions::Sessions(CernereClient& client, std::function<support::UtcTime()> clock)
    : client_(client), clock_(std::move(clock)) {}

bool Sessions::add(ServiceGrant grant, const std::string& session) {
    constexpr std::size_t kMaxSessions = 10'000;
    constexpr std::chrono::minutes kLongestSession{15};
    const std::scoped_lock lock(mutex_);
    const support::UtcTime now = clock_();
    std::erase_if(sessions_, [&](const auto& entry) { return entry.second->expires_at <= now; });
    if (!is_token_shape(session) || sessions_.contains(session) ||
        sessions_.size() >= kMaxSessions || grant.session_binding != sha256_base64url(session) ||
        grant.project_key != kProjectKey || grant.user.id.empty() || grant.expires_at <= now ||
        grant.expires_at > now + kLongestSession) {
        return false;
    }
    auto owned = std::make_shared<Owned>();
    owned->expires_at = grant.expires_at;
    owned->grant = std::move(grant);
    sessions_.emplace(session, std::move(owned));
    return true;
}

std::optional<access::SessionUser> Sessions::check(const std::string& session) {
    const std::shared_ptr<Owned> owned = find(session);
    if (!owned) return std::nullopt;
    const support::Expected<ServiceGrant> checked = client_.check(owned->grant);
    {
        const std::scoped_lock lock(mutex_);
        const auto found = sessions_.find(session);
        if (found == sessions_.end() || found->second != owned) return std::nullopt;
        // 期限が延びた応答は、受け付けない
        if (checked && checked->expires_at <= owned->expires_at && owned->expires_at > clock_()) {
            owned->expires_at = checked->expires_at;
            return access::SessionUser{.user_id = owned->grant.user.id,
                                       .display_name = owned->grant.user.display_name};
        }
    }
    end(session, owned);
    return std::nullopt;
}

bool Sessions::revoke(const std::string& session) {
    const std::shared_ptr<Owned> owned = find(session);
    if (!owned) return true; // もう終わっている
    end(session, owned);
    return client_.revoke(owned->grant);
}

bool Sessions::run(const std::string& session, const std::string& user_id,
                   const ServiceOperation& operation, const std::function<void()>& execute) {
    const std::shared_ptr<Owned> owned = find(session);
    if (!owned || owned->grant.user.id != user_id) return false;
    if (client_.authorize(owned->grant, operation)) {
        const std::scoped_lock lock(owned->in_use);
        if (is_current(session, owned)) {
            execute();
            return true;
        }
    }
    end(session, owned);
    return false;
}

std::shared_ptr<Sessions::Owned> Sessions::find(const std::string& session) {
    const std::scoped_lock lock(mutex_);
    const auto found = sessions_.find(session);
    if (found == sessions_.end()) return nullptr;
    if (found->second->expires_at <= clock_()) {
        sessions_.erase(found);
        return nullptr;
    }
    return found->second;
}

bool Sessions::is_current(const std::string& session, const std::shared_ptr<Owned>& owned) {
    return find(session) == owned;
}

void Sessions::end(const std::string& session, const std::shared_ptr<Owned>& owned) {
    {
        const std::scoped_lock lock(mutex_);
        const auto found = sessions_.find(session);
        if (found != sessions_.end() && found->second == owned) sessions_.erase(found);
    }
    const std::scoped_lock finished(owned->in_use);
}

} // namespace tendentia::login
