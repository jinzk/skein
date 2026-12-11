#ifndef SKI_HTTP_BODY_H
#define SKI_HTTP_BODY_H

#include "http.h"
#include "http1_parser.h"

#include <deque>
#include <memory>
#include <string>

namespace ski {
namespace http_internal {

struct http1_pull_body : request_body {
    value_t *stream = NULL;
    http1::parser parser;
    std::deque<std::string> chunks;
    bool complete = false;
    bool failed = false;
    std::string error;
    long long timeout_ms = 0;

    http1_pull_body(value_t *socket, long long timeout,
                    const http1::parser_options &options);

    ~http1_pull_body();

    bool next(value_t *&value, bool &done) override;
};

bool read_request_headers_async(
    value_t *socket, long long timeout_ms, http1::message &message,
    std::shared_ptr<http1_pull_body> &body, bool *clean_eof,
    const http1::parser_options &options);

void drain_http1_pull_body(const std::shared_ptr<http1_pull_body> &body);

} // namespace http_internal
} // namespace ski

#endif
