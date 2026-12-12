#ifndef SKI_HTTP1_CLIENT_UTIL_H
#define SKI_HTTP1_CLIENT_UTIL_H

#include "http_url.h"
#include "valuetype.h"

#include <string>

namespace ski {
namespace http_internal {

std::string build_request(const std::string &method, const url_parts &url,
                          value_t *headers, const std::string &body,
                          bool keep_alive, bool chunked = false,
                          bool upgrade = false);
value_t *copy_headers(value_t *headers);
value_t *redirect_options(value_t *base, value_t *headers,
                          bool keep_body_stream);
bool apply_response_decompression(value_t *response);

} // namespace http_internal
} // namespace ski

#endif
