#ifndef SKI_HTTP1_POOL_H
#define SKI_HTTP1_POOL_H

#include "valuetype.h"

#include <chrono>
#include <string>

namespace ski {
namespace http_internal {

struct pooled_connection {
    value_t *stream = NULL;
    std::string key;
    std::chrono::steady_clock::time_point last_used;
    bool in_use = false;
};

pooled_connection *pool_acquire(const std::string &key);
pooled_connection *pool_add(const std::string &key, value_t *stream);
void pool_release(pooled_connection *connection);
void pool_discard(pooled_connection *connection);
void pool_shutdown();

} // namespace http_internal
} // namespace ski

#endif
