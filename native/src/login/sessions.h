// Domain: service-runtime
#pragma once
// ログインしている人。このプロセスのメモリだけに持ち、起動し直すと全員がログアウトする
//   ブラウザには乱数だけを渡す。使うたびに Cernere へ確かめ、確かめられなければ終わらせる
#include "access/gate.h"
#include "login/cernere_client.h"
#include "support/utc_time.h"

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace tendentia::login {

// Thread-safety: thread-safe
class Sessions {
public:
    explicit Sessions(CernereClient& client,
                      std::function<support::UtcTime()> clock = support::current_time);

    // session は random_token() で作り、grant を結び付けた値。受け付けられなければ false
    [[nodiscard]] bool add(ServiceGrant grant, const std::string& session);
    // Cernere に確かめる。知らない値なら、通信せずに nullopt
    [[nodiscard]] std::optional<access::SessionUser> check(const std::string& session);
    // こちらのログインを先に終わらせてから、Cernere に失効を頼む。確かめられなければ false
    [[nodiscard]] bool revoke(const std::string& session);
    // 許可を取れて、まだ本人のログインが続いているときだけ execute を呼ぶ。呼ばなければ false
    //   execute の例外はそのまま通す (書けたかは分からないので、ログインは残し、やり直しもしない)
    [[nodiscard]] bool run(const std::string& session, const std::string& user_id,
                           const ServiceOperation& operation, const std::function<void()>& execute);

private:
    struct Owned {
        ServiceGrant grant;
        support::UtcTime expires_at; // Sessions::mutex_ が守る。延びることはない
        std::mutex in_use;           // 操作の最中に終わらせるときは、操作の終わりを待つ
    };
    [[nodiscard]] std::shared_ptr<Owned> find(const std::string& session);
    [[nodiscard]] bool is_current(const std::string& session, const std::shared_ptr<Owned>& owned);
    // もう入れ替わっていれば何もしない
    void end(const std::string& session, const std::shared_ptr<Owned>& owned);

    CernereClient& client_;
    std::function<support::UtcTime()> clock_;
    std::mutex mutex_;
    std::map<std::string, std::shared_ptr<Owned>> sessions_;
};

} // namespace tendentia::login
