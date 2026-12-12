#ifndef SKI_HTTP_ASYNC_H
#define SKI_HTTP_ASYNC_H

#include "task.h"
#include "valuetype.h"

namespace ski {
namespace http_internal {

value_t *await_task_value(value_t *task_value);
bool async_write(value_t *socket, const std::string &data,
                 long long timeout_ms);
bool await_task_timeout(const task_ptr &task, long long timeout_ms);

} // namespace http_internal
} // namespace ski

#endif
