// Domain: native-foundation
#pragma once
// 環境変数を読む。無いことと空文字列を区別する (Node の process.env と同じ)
#include <functional>
#include <optional>
#include <string>

namespace tendentia::support {

using EnvironmentLookup = std::function<std::optional<std::string>(const char*)>;

[[nodiscard]] std::optional<std::string> read_environment(const char* name);

} // namespace tendentia::support
