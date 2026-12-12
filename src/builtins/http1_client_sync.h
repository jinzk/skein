#ifndef SKI_HTTP1_CLIENT_SYNC_H
#define SKI_HTTP1_CLIENT_SYNC_H

#include "valuetype.h"

#include <string>
#include <vector>

namespace ski {
namespace http_internal {

value_t *do_request_once(const std::string &method,
                         const std::string &url_text, value_t *options,
                         value_t *body_override);
value_t *do_request(const std::string &method, const std::string &url_text,
                    value_t *options, value_t *body_override);
value_t *http_request(const std::vector<value_t *> &args);
value_t *http_get(const std::vector<value_t *> &args);
value_t *http_post(const std::vector<value_t *> &args);

} // namespace http_internal
} // namespace ski

#endif
