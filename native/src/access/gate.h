// Domain: service-runtime
#pragma once
// だれの、どの要求を通すかを決める
//   - 同じ端末からは通し、変更もできる。viewer は、同じ端末からでもサイトの変更を受け付けない
//   - 公開の URL へは、Cloudflare Access が無ければ閲覧だけを誰でも、あれば JWT
//   の正しい要求だけを通す
//   - 本人の好みとログインの書き込みは、公開の URL と同じ Origin から来たものだけを通す
//   - それ以外は 403
#include "access/cf_access.h"
#include "access/entrance.h"
#include "access/same_machine.h"

#include <portus/http.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace tendentia::access {

inline constexpr std::string_view kSessionCookie = "td_session";

// ログインしている人 (Cernere の利用者)
struct SessionUser {
    std::string user_id;
    std::optional<std::string> display_name;

    bool operator==(const SessionUser&) const = default;
};
// ログインの cookie の値から本人を引く。正しくない、期限切れなら nullopt
using SessionLookup = std::function<std::optional<SessionUser>(const std::string& cookie)>;

// 何を書き換える要求か
enum class Scope {
    Site,     // 設定と巡回
    Personal, // 本人の好み (興味と、開いた記録)
    Session,  // ログインとログアウト
};

struct Decision {
    bool is_allowed = false;
    bool can_edit = false;           // サイトの設定と巡回を変えてよいか
    std::optional<SessionUser> user; // 本人の好みを扱う要求のときだけ調べる
    std::string reason;              // 断る理由。画面に出る

    bool operator==(const Decision&) const = default;
};

struct GateOptions {
    PublicEntrance entrance;
    std::shared_ptr<CfAccessVerifier> verifier; // 無ければ、公開の URL は閲覧だけ
    bool is_read_only = false;                  // viewer
    SessionLookup find_user;                    // 無ければ、だれもログインしていない扱い
    std::function<MachineNames()> machine_names = current_machine_names;
};

// Thread-safety: thread-safe
class Gate {
public:
    explicit Gate(GateOptions options);

    [[nodiscard]] Decision decide(const portus::RequestContext& request,
                                  Scope scope = Scope::Site) const;
    // 公開の URL の名前で来た要求か
    [[nodiscard]] bool is_public_host(const portus::RequestContext& request) const;

private:
    [[nodiscard]] Decision decide_site(const portus::RequestContext& request,
                                       bool is_reading) const;
    [[nodiscard]] Decision decide_personal_write(const portus::RequestContext& request, Scope scope,
                                                 bool is_logged_in) const;
    [[nodiscard]] bool is_from_own_page(const portus::RequestContext& request) const;

    GateOptions options_;
};

[[nodiscard]] bool is_reading(std::string_view method);

} // namespace tendentia::access
