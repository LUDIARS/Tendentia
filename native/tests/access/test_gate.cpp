// Domain: service-runtime
#include "access/entrance.h"
#include "access/gate.h"
#include "access/same_machine.h"
#include "testing.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tendentia::access;

using HeaderPairs = std::vector<std::pair<std::string, std::string>>;

constexpr const char* kOutside = "192.0.2.9";
constexpr const char* kPublicHost = "tendentia.example.com";
constexpr const char* kPublicOrigin = "https://tendentia.example.com";

portus::RequestContext request(const std::string& method, const HeaderPairs& headers,
                               const std::string& remote = kOutside,
                               const std::string& path = "/api/trend-crawler/access") {
    portus::RequestContext context;
    context.method = method;
    context.path = path;
    context.remote_addr = remote;
    for (const auto& [name, value] : headers) context.headers.add(name, value);
    return context;
}

MachineNames machine() {
    return {.hostname = "head-office.local", .addresses = {"192.0.2.10", "2001:db8::a%eth0"}};
}

GateOptions gate_options(bool is_read_only = false) {
    GateOptions options;
    options.entrance = {.origin = kPublicOrigin, .hosts = {kPublicHost}};
    options.is_read_only = is_read_only;
    options.find_user = [](const std::string& cookie) {
        return cookie == "known"
                   ? std::optional(SessionUser{.user_id = "u1", .display_name = "Neko"})
                   : std::nullopt;
    };
    options.machine_names = machine;
    return options;
}

tendentia::support::EnvironmentLookup environment(HeaderPairs values) {
    return [values = std::move(values)](const std::string& name) -> std::optional<std::string> {
        for (const auto& [key, value] : values)
            if (key == name) return value;
        return std::nullopt;
    };
}

std::string outcome(const Decision& decision) {
    if (!decision.is_allowed) return decision.reason;
    return std::string(decision.can_edit ? "edit" : "view") +
           (decision.user ? " as " + decision.user->user_id : "");
}

} // namespace

TENDENTIA_TEST("公開の入口: https の Origin と、正しいホスト名だけを受け付ける") {
    const auto none = read_public_entrance(environment({}));
    TENDENTIA_CHECK(none && !none->origin && none->hosts.empty());
    const auto entrance =
        read_public_entrance(environment({{"TENDENTIA_SELF_URL", " https://tendentia.example.com "},
                                          {"LUDIARS_ALLOWED_HOSTS", " .Example.net, a.test ,"}}));
    TENDENTIA_CHECK(entrance && entrance->origin == kPublicOrigin);
    TENDENTIA_CHECK(entrance->hosts ==
                    std::vector<std::string>({".example.net", "a.test", kPublicHost}));
    for (const char* wrong : {"http://tendentia.example.com", "https://tendentia.example.com/path",
                              "https://tendentia.example.com/", "tendentia"})
        TENDENTIA_CHECK(!read_public_entrance(environment({{"TENDENTIA_SELF_URL", wrong}})));
    for (const char* wrong : {"bad host", "-a.test", "a..test", "a.test:80", "."})
        TENDENTIA_CHECK(!read_public_entrance(environment({{"LUDIARS_ALLOWED_HOSTS", wrong}})));
}

TENDENTIA_TEST("公開のホスト名: 先頭の点は配下も含み、混ぜ物のある Host は断る") {
    const std::vector<std::string> hosts{".example.net", kPublicHost};
    for (const char* known :
         {"tendentia.example.com", "TENDENTIA.example.com:8443", "example.net", "x.y.example.net"})
        TENDENTIA_CHECK(matches_host(known, hosts));
    for (const char* unknown :
         {"", "evil.com", "evilexample.net", "tendentia.example.com@evil.com",
          "tendentia.example.com, evil.com", "evil.com/tendentia.example.com"})
        TENDENTIA_CHECK(!matches_host(unknown, hosts));
}

TENDENTIA_TEST("同じ端末: 自分のアドレスから、自分の名前で、同じ出所の要求だけ") {
    const auto same = [](const HeaderPairs& headers, const std::string& remote) {
        return is_same_machine(request("GET", headers, remote), machine());
    };
    TENDENTIA_CHECK(same({{"host", "127.0.0.1:4450"}}, "127.0.0.1"));
    TENDENTIA_CHECK(same({{"host", "[::1]:4450"}}, "::ffff:127.0.0.1"));
    TENDENTIA_CHECK(same({{"host", "Head-Office:4450"}}, "192.0.2.10"));
    TENDENTIA_CHECK(same({{"host", "head-office.local."}}, "2001:DB8::A"));
    TENDENTIA_CHECK(!same({{"host", "127.0.0.1:4450"}}, kOutside));    // LAN のほかの端末
    TENDENTIA_CHECK(!same({{"host", "rebind.example"}}, "127.0.0.1")); // 名前の付け替え
    TENDENTIA_CHECK(!same({}, "127.0.0.1"));
    const auto from = [&](const char* origin, HeaderPairs headers = {}) {
        headers.insert(headers.end(), {{"host", "localhost:4450"}, {"origin", origin}});
        return same(headers, "127.0.0.1");
    };
    TENDENTIA_CHECK(from("http://localhost:4450"));
    TENDENTIA_CHECK(!from("http://localhost:9999"));
    TENDENTIA_CHECK(!from("null"));
    TENDENTIA_CHECK(!from("https://localhost:4450"));
    TENDENTIA_CHECK(from("https://localhost:4450", {{"x-forwarded-proto", "https, http"}}));
}

TENDENTIA_TEST("この端末の名前とアドレスが引ける") {
    const MachineNames found = current_machine_names();
    TENDENTIA_CHECK(!found.hostname.empty());
    TENDENTIA_CHECK(
        is_same_machine(request("GET", {{"host", found.hostname}}, "127.0.0.1"), found));
}

TENDENTIA_TEST("全公開の入口: 閲覧は誰でも、変更はこの端末からだけ") {
    const Gate gate(gate_options());
    const auto at = [&](const std::string& method, const char* host, const char* remote) {
        return outcome(gate.decide(request(method, {{"host", host}}, remote)));
    };
    TENDENTIA_CHECK_TEXT(at("PUT", "127.0.0.1:4450", "127.0.0.1"), "edit");
    TENDENTIA_CHECK_TEXT(at("GET", kPublicHost, kOutside), "view");
    TENDENTIA_CHECK_TEXT(at("HEAD", kPublicHost, kOutside), "view");
    TENDENTIA_CHECK_TEXT(at("PUT", kPublicHost, kOutside),
                         "公開 URL からは閲覧だけできます (変更はこの端末から)");
    TENDENTIA_CHECK_TEXT(at("GET", "evil.com", kOutside), "この端末か公開 URL からだけ開けます");
}

TENDENTIA_TEST("viewer: 同じ端末からでもサイトの変更を断る") {
    const Gate gate(gate_options(true));
    const HeaderPairs local{{"host", "127.0.0.1:4450"}};
    TENDENTIA_CHECK_TEXT(outcome(gate.decide(request("GET", local, "127.0.0.1"))), "view");
    TENDENTIA_CHECK_TEXT(outcome(gate.decide(request("PUT", local, "127.0.0.1"))),
                         "この Tendentia は閲覧専用です (変更は本社の Tendentia で)");
}

TENDENTIA_TEST("本人の好み: ログインした人が、公開の画面から JSON で送ったときだけ書ける") {
    const Gate gate(gate_options(true));
    const auto write = [&](HeaderPairs headers, Scope scope = Scope::Personal) {
        headers.emplace_back("host", kPublicHost);
        return outcome(gate.decide(request("PUT", headers), scope));
    };
    const std::pair<std::string, std::string> login{"cookie", "td_session=known"};
    const std::pair<std::string, std::string> own_page{"origin", kPublicOrigin};
    const std::pair<std::string, std::string> json{"content-type", "application/json; charset=x"};
    const std::string only_own_json = "同じサイトの JSON 要求だけを受け付けます";
    TENDENTIA_CHECK_TEXT(write({login, own_page, json}), "view as u1");
    TENDENTIA_CHECK_TEXT(write({own_page, json}), "ログインすると自分の好みを記録できます");
    TENDENTIA_CHECK_TEXT(write({login, json}), only_own_json);
    TENDENTIA_CHECK_TEXT(write({login, json, {"origin", "https://evil.com"}}), only_own_json);
    TENDENTIA_CHECK_TEXT(write({login, own_page, {"content-type", "text/plain"}}), only_own_json);
    TENDENTIA_CHECK_TEXT(write({own_page, json}, Scope::Session), "view");
    TENDENTIA_CHECK_TEXT(write({json}, Scope::Session), only_own_json);
    TENDENTIA_CHECK_TEXT(write({{"cookie", "td_session=expired"}, own_page, json}),
                         "ログインをやり直してください");
}

TENDENTIA_TEST("collector: 同じ端末からは、ログインせずにサイトの好みを書ける") {
    const Gate gate(gate_options());
    const auto write = [&](const char* host, const char* remote) {
        return outcome(gate.decide(request("PUT", {{"host", host}}, remote), Scope::Personal));
    };
    TENDENTIA_CHECK_TEXT(write("localhost", "127.0.0.1"), "edit");
    TENDENTIA_CHECK_TEXT(write(kPublicHost, kOutside), "別のサイトからの要求は受け付けません");
    TENDENTIA_CHECK_TEXT(write("evil.com", kOutside), "この端末か公開 URL からだけ開けます");
}

TENDENTIA_TEST("本人の分を返す読み取りだけ、ログインを調べる") {
    const Gate gate(gate_options());
    const HeaderPairs headers{{"host", kPublicHost}, {"cookie", "td_session=expired"}};
    TENDENTIA_CHECK_TEXT(outcome(gate.decide(request("GET", headers))),
                         "ログインをやり直してください");
    TENDENTIA_CHECK_TEXT(outcome(gate.decide(request("GET", headers, kOutside, "/"))), "view");
}
