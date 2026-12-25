// Domain: service-runtime
#include "app/personal.h"

#include "app/reply.h"

#include <stdexcept>
#include <utility>

namespace tendentia::app {

portus::Reply run_personal(const PersonalRunner& run, const portus::RequestContext& request,
                           const std::optional<access::SessionUser>& user,
                           const PersonalOperationView& operation,
                           const std::function<portus::Reply()>& execute) {
    constexpr int kUnavailable = 503;
    if (!user) return execute();
    if (!run) throw std::logic_error("ログインした人の操作を確かめる口が渡されていません");
    support::Expected<portus::Reply> reply = run(request, *user, operation, execute);
    if (!reply) {
        return error_reply(kUnavailable,
                           "本人の操作を確認できません。ログインをやり直してください");
    }
    return std::move(reply).value();
}

} // namespace tendentia::app
