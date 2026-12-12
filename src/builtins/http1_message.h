#ifndef SKI_HTTP1_MESSAGE_H
#define SKI_HTTP1_MESSAGE_H

#include "http1_parser.h"
#include "http_body.h"
#include "valuetype.h"

#include <string>

namespace ski {
namespace http_internal {

bool body_value(value_t *value, std::string &out, const char *who);
const char *reason_phrase(int status);
value_t *make_response(const http1::message &message);
value_t *make_request(value_t *client,
                      const http1::message &message);
value_t *make_pull_request(
    value_t *stream, const http1::message &message,
    const std::shared_ptr<http1_pull_body> &body);
void fill_request_context(value_t *request,
                          const std::string &target,
                          value_t *header_values);
value_t *parse_query_string(const std::string &query);
std::string build_response(int status, value_t *headers,
                           const std::string &body, bool keep_alive,
                           std::string &error, bool chunked = false);

} // namespace http_internal
} // namespace ski

#endif
