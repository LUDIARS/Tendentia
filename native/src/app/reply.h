// Domain: service-runtime
#pragma once
// Node 版 (Hono) と同じ見出しの応答
#include <portus/http.hpp>
#include <portus/json.hpp>

#include <string>
#include <string_view>

namespace tendentia::app {

[[nodiscard]] portus::Reply json_reply(const portus::Json& data, int status = 200);
[[nodiscard]] portus::Reply json_text_reply(std::string body); // 組み立て済みの JSON
[[nodiscard]] portus::Reply error_reply(int status, std::string_view message); // {"error":…}
[[nodiscard]] portus::Reply text_reply(int status, std::string_view text);

} // namespace tendentia::app
