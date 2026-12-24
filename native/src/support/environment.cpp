// Domain: native-foundation
#include "support/environment.h"

#include <cstdlib>
#include <memory>

namespace tendentia::support {

std::optional<std::string> read_environment(const char* name) {
#ifdef _WIN32
    // MSVC は getenv を非推奨にしているので、複製を受け取る版を使う
    char* raw = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&raw, &length, name) != 0 || raw == nullptr) return std::nullopt;
    const std::unique_ptr<char, decltype(&std::free)> value(raw, &std::free);
    return std::string(value.get());
#else
    const char* value = std::getenv(name);
    if (value == nullptr) return std::nullopt;
    return std::string(value);
#endif
}

} // namespace tendentia::support
