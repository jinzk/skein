#ifndef SKI_HTTP_MESSAGE_H
#define SKI_HTTP_MESSAGE_H

#include "http1_parser.h"
#include "valuetype.h"

#include <cstddef>

namespace ski {
namespace http_internal {

bool read_message(value_t *socket, bool request, long long timeout_ms,
                  http1::message &message, bool *clean_eof = NULL,
                  bool *timed_out = NULL, value_t *on_body = NULL,
                  std::size_t max_body_bytes = 16 * 1024 * 1024,
                  std::size_t max_header_bytes = 64 * 1024,
                  std::size_t max_headers = 100);

bool read_message_async(value_t *socket, bool request, long long timeout_ms,
                        http1::message &message, value_t *on_body = NULL,
                        std::size_t max_body_bytes = 16 * 1024 * 1024,
                        bool *clean_eof = NULL,
                        std::size_t max_header_bytes = 64 * 1024,
                        std::size_t max_headers = 100);

} // namespace http_internal
} // namespace ski

#endif
