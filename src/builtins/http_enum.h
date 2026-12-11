#ifndef SKI_HTTP_ENUM_H
#define SKI_HTTP_ENUM_H

#include "valuetype.h"

#include <string>

namespace ski {
namespace http_internal {

bool http_protocol_name_from_enum(value_t *value, std::string &out);
bool http_same_site_name_from_enum(value_t *value, std::string &out);

} // namespace http_internal
} // namespace ski

#endif
