#include "http_async.h"

#include "fiber.h"
#include "task.h"

namespace ski {
namespace http_internal {

value_t *await_task_value(value_t *task_value) {
    if (!task_value)
        return NULL;
    task_ptr task;
    if (!get_task_value(task_value, task)) {
        freeval(task_value);
        return NULL;
    }
    freeval(task_value);
    return fiber_await_task(task);
}

} // namespace http_internal
} // namespace ski
