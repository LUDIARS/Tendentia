// Domain: service-runtime
#pragma once
// 同じ端末から、その端末自身の名前かアドレスで開いた要求か。LAN
// のほかの端末と、名前を付け替えて入ってくる ページ (DNS rebinding) は通さない
#include <portus/http.hpp>

#include <string>
#include <vector>

namespace tendentia::access {

// この端末の名前とアドレス。VPN などで変わるので、要求のたびに調べ直す
struct MachineNames {
    std::string hostname; // 小文字
    std::vector<std::string> addresses;
};
[[nodiscard]] MachineNames current_machine_names();

[[nodiscard]] bool is_same_machine(const portus::RequestContext& request,
                                   const MachineNames& machine);

} // namespace tendentia::access
