#ifndef SKI_NATIVE_ASYNC_H
#define SKI_NATIVE_ASYNC_H

#include "runtime_context.h"
#include "ski_module.h"

namespace ski {
namespace native_async {

/* Install the ABI v2 task hooks on a freshly created ski_context. */
void install(ski_context *ctx);

/* Schedule `work` on a worker thread.  `finish` runs on the owner thread and
 * its result completes the returned standard task value. */
struct value_t *call_async(ski_task_work_fn work,
                           ski_task_finish_fn finish,
                           ski_task_destroy_fn destroy, void *data);

/* True when the standard task has been cancelled.  Safe from worker threads. */
bool task_cancelled(struct value_t *task);

/* ABI v4: copy `callee`/`args` and queue them for execution on the owner
 * thread.  Thread-safe, including from call_async workers.  Returns 0 on
 * failure.  `cancel_post_callback` is also thread-safe. */
ski_post_id post_callback(ski_context *ctx, const struct value_t *callee,
                            const struct value_t *const *args, size_t argc);
bool cancel_post_callback(ski_context *ctx, ski_post_id id);

/* Drain completed native jobs on the owner thread.  Called by fiber_pump(). */
void background_drain();

/* Join and release all outstanding jobs at thread shutdown. */
void shutdown();

} // namespace native_async
} // namespace ski

#endif
