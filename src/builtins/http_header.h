#ifndef SKI_HTTP_HEADER_H
#define SKI_HTTP_HEADER_H

#include "http1_parser.h"

#include <string>

struct value_t;

namespace ski {
namespace http_internal {

bool header_exists(value_t *headers, const char *name);
std::string header_value(value_t *headers, const char *name);
bool headers_request_close(value_t *headers);
bool append_headers(std::string &out, value_t *headers, std::string &error);

value_t *headers_dict(const http1::message &message);
std::string trim_header_text(const std::string &text);

value_t *make_header_values_dict();
void add_header_value(value_t *values, const std::string &name,
                      const std::string &value);
std::string first_header_value(value_t *values, const char *name);
std::string compute_request_id(value_t *header_values);
void add_trace_context(value_t *request, value_t *header_values);

} // namespace http_internal
} // namespace ski

#endif
