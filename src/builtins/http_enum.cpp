#include "http_enum.h"

#include "builtin_enum.h"

namespace ski {
namespace http_internal {

bool http_protocol_name_from_enum(value_t *value, std::string &out) {
    int variant = -1;
    if (!builtin_enum_arg(value, "std.http", "Protocol", variant))
        return false;
    const std::string name = builtin_enum_variant_name(value);
    if (name == "Auto") {
        out = "auto";
        return true;
    }
    if (name == "Http1") {
        out = "http1";
        return true;
    }
    if (name == "Http2") {
        out = "http2";
        return true;
    }
    return false;
}

bool http_same_site_name_from_enum(value_t *value, std::string &out) {
    int variant = -1;
    if (!builtin_enum_arg(value, "std.http", "SameSite", variant))
        return false;
    const std::string name = builtin_enum_variant_name(value);
    if (name == "Lax") {
        out = "Lax";
        return true;
    }
    if (name == "Strict") {
        out = "Strict";
        return true;
    }
    if (name == "None") {
        out = "None";
        return true;
    }
    return false;
}

} // namespace http_internal
} // namespace ski
