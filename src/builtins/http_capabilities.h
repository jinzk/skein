#ifndef SKI_HTTP_CAPABILITIES_H
#define SKI_HTTP_CAPABILITIES_H

#include "http.h"
#include "http_server_internal.h"
#include "valuetype.h"

#include <string>

namespace ski {
namespace http_internal {

http_capabilities make_capabilities(const std::string &strategy, bool tls,
                                    bool http2, bool stream_body);
bool capability_enabled(const http_capabilities &caps,
                        const std::string &name);
value_t *capabilities_value(const http_capabilities &caps);
value_t *thread_server_response(int status, const std::string &message);
std::string http_platform_name();
bool request_unsupported_feature(value_t *request, std::string &message,
                                 bool allow_sse,
                                 bool allow_websocket = false);

} // namespace http_internal
} // namespace ski

#endif
