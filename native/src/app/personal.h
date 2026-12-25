// Domain: service-runtime
#pragma once
// ログインした本人の操作を、本人の確認と一緒に行う
#include "access/gate.h"
#include "support/expected.h"

#include <portus/http.hpp>

#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace tendentia::app {

// Cernere に登録してある操作。画面の経路から行うときも、登録してある API のパスで許可を取る
struct PersonalOperationView {
    std::string_view action;
    std::string_view path;
};

// 確かめられなければ失敗。execute の例外はそのまま通す
using PersonalRunner = std::function<support::Expected<portus::Reply>(
    const portus::RequestContext& request, const access::SessionUser& user,
    const PersonalOperationView& operation, const std::function<portus::Reply()>& execute)>;

// ログインしていなければ、そのまま行う。確かめられなければ 503 を返し、行わない
//   user があるのに run が空なら std::logic_error
[[nodiscard]] portus::Reply run_personal(const PersonalRunner& run,
                                         const portus::RequestContext& request,
                                         const std::optional<access::SessionUser>& user,
                                         const PersonalOperationView& operation,
                                         const std::function<portus::Reply()>& execute);

} // namespace tendentia::app
