#ifndef SKI_HTTP1_CLIENT_ASYNC_H
#define SKI_HTTP1_CLIENT_ASYNC_H

#include "valuetype.h"

#include <string>
#include <vector>

namespace ski {
namespace http_internal {

value_t *await_task_value_timeout(value_t *task_value, long long timeout_ms,
                                  bool &timed_out);
value_t *async_connect(const std::string &host, int port,
                       long long timeout_ms);
value_t *do_request_async_once(const std::string &method,
                               const std::string &url_text,
                               value_t *options, value_t *body_override);
value_t *do_request_async(const std::string &method,
                          const std::string &url_text, value_t *options,
                          value_t *body_override);
value_t *http_request_async(const std::vector<value_t *> &args);
value_t *http_get_async(const std::vector<value_t *> &args);
value_t *http_post_async(const std::vector<value_t *> &args);

} // namespace http_internal
} // namespace ski

#endif
