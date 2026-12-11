#ifndef SKI_HTTP_COOKIE_H
#define SKI_HTTP_COOKIE_H

#include "http1_parser.h"
#include "valuetype.h"

#include <vector>

namespace ski {
namespace http_internal {

value_t *cookies_from_header_values(value_t *header_values);
value_t *set_cookie_list(const std::vector<http1::header> &headers);
value_t *http_cookies(const std::vector<value_t *> &args);

} // namespace http_internal
} // namespace ski

#endif
