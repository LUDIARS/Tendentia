// Domain: native-foundation
#include "support/command_options.h"

#include <cstddef>

namespace tendentia::support {
namespace {

std::string usage_of(std::span<const CommandOptionView> options) {
    std::string usage = "expected arguments:";
    for (const CommandOptionView& option : options) {
        const std::string name(option.name);
        usage += option.is_required ? " " + name : " [" + name + "]";
    }
    return usage;
}

} // namespace

Expected<std::vector<std::string>> read_options(std::span<const std::string_view> arguments,
                                                std::span<const CommandOptionView> options) {
    std::vector<std::string> values(options.size());
    if (arguments.size() % 2 != 0) return failure(usage_of(options));
    for (std::size_t at = 0; at < arguments.size(); at += 2) {
        std::size_t index = 0;
        while (index < options.size() && options[index].name != arguments[at]) ++index;
        const std::string_view value = arguments[at + 1];
        if (index == options.size() || !values[index].empty() || value.empty())
            return failure(usage_of(options));
        values[index] = value;
    }
    for (std::size_t index = 0; index < options.size(); ++index)
        if (options[index].is_required && values[index].empty()) return failure(usage_of(options));
    return values;
}

} // namespace tendentia::support
