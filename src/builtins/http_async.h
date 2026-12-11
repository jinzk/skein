#ifndef SKI_HTTP_ASYNC_H
#define SKI_HTTP_ASYNC_H

#include "valuetype.h"

namespace ski {
namespace http_internal {

value_t *await_task_value(value_t *task_value);

} // namespace http_internal
} // namespace ski

#endif
