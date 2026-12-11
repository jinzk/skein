#ifndef SKI_HTTP_RESPONSE_H
#define SKI_HTTP_RESPONSE_H

#include "valuetype.h"

#include <string>
#include <vector>

namespace ski {
namespace http_internal {

value_t *json_response_value(long long status, value_t *value,
                             value_t *headers, std::string &error);
value_t *json_error_response(long long status, const std::string &code,
                             const std::string &message,
                             const std::string &request_id);
value_t *http_json_response(const std::vector<value_t *> &args);
value_t *http_json_error(const std::vector<value_t *> &args);
value_t *http_set_cookie(const std::vector<value_t *> &args);
value_t *http_upgrade(const std::vector<value_t *> &args);
value_t *http_close(const std::vector<value_t *> &args);

} // namespace http_internal
} // namespace ski

#endif
