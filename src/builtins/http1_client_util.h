#ifndef SKI_HTTP1_CLIENT_UTIL_H
#define SKI_HTTP1_CLIENT_UTIL_H

#include "http_url.h"
#include "valuetype.h"

#include "fiber.h"

#include <cstddef>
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
std::string hex_size(std::size_t size);
bool write_stream_data(value_t *stream, const std::string &data,
                       long long timeout_ms, bool async);
bool write_chunked_body(value_t *stream,
                        const generator_ptr &generator,
                        long long timeout_ms, bool async);
bool is_redirect_status(int status);
value_t *redirect_headers(value_t *headers, bool cross_origin);

} // namespace http_internal
} // namespace ski

#endif
