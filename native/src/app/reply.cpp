// Domain: service-runtime
#include "app/reply.h"

#include <utility>

namespace tendentia::app {

using portus::Json;
using portus::Reply;

Reply json_reply(const Json& data, int status) {
    return {status, data.dump(), {{"content-type", "application/json"}}};
}

Reply json_text_reply(std::string body) {
    return {200, std::move(body), {{"content-type", "application/json; charset=UTF-8"}}};
}

Reply error_reply(int status, std::string_view message) {
    return json_reply(Json::object({{"error", std::string(message)}}), status);
}

Reply text_reply(int status, std::string_view text) {
    return {status, std::string(text), {{"content-type", "text/plain; charset=UTF-8"}}};
}

} // namespace tendentia::app
