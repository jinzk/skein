#ifndef SKI_LOG_LEVELS_H
#define SKI_LOG_LEVELS_H

#include <cstddef>
#include <string_view>

namespace ski::log_levels {

struct level_info {
    std::string_view name;
    std::string_view label;
};

inline constexpr level_info levels[] = {
    {"trace", "TRACE"},
    {"debug", "DEBUG"},
    {"info", "INFO"},
    {"warn", "WARN"},
    {"error", "ERROR"},
};

inline constexpr std::size_t level_count =
    sizeof(levels) / sizeof(levels[0]);

} // namespace ski::log_levels

#endif
