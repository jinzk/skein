#include "thread_channel.h"
#include "thread_channel_internal.h"

#include "builtin_ids.h"
#include "builtins.h"
#include "cycle.h"
#include "dict.h"
#include "error_report.h"
#include "eval.h"
#include "eval_context.h"
#include "event_loop.h"
#include "fiber.h"
#include "gc_roots.h"
#include "gc.h"
#include "native_async.h"
#include "os_info_builtin.h"
#include "package.h"
#include "parser_lock.h"
#include "path.h"
#include "platform.h"
#include "refvalue.h"
#include "runtime_context.h"
#include "runtime_state.h"
#include "scopestack.h"
#include "std_namespace.h"
#include "structtype.h"
#include "symbol.h"
#include "task.h"
#include "vm.h"
#ifdef SKI_ENABLE_FFI
#include "ffi_module.h"
#endif

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <algorithm>
#include <atomic>

namespace ski {
namespace thread_internal {

std::shared_ptr<message_state> make_message_state() {
    std::shared_ptr<message_state> state =
        std::make_shared<message_state>();
    register_message_state(state);
    return state;
}

std::shared_ptr<channel_state> make_channel_state(long long capacity) {
    std::shared_ptr<channel_state> state =
        std::make_shared<channel_state>(capacity);
    register_channel_state(state);
    return state;
}

std::shared_ptr<endpoint_pair_state> make_endpoint_pair(long long capacity) {
    std::shared_ptr<endpoint_pair_state> state =
        std::make_shared<endpoint_pair_state>();
    state->parent_to_child = make_channel_state(capacity);
    state->child_to_parent = make_channel_state(capacity);
    register_endpoint_pair_state(state);
    return state;
}

std::shared_ptr<thread_endpoint_state> make_endpoint_state() {
    std::shared_ptr<thread_endpoint_state> state =
        std::make_shared<thread_endpoint_state>();
    register_endpoint_state(state);
    return state;
}

void wake_fiber_handles(const std::vector<void *> &handles) {
    for (void *handle : handles)
        event_loop_wake(handle);
}

void add_fiber_handle(std::vector<void *> &handles, void *handle) {
    if (handle)
        handles.push_back(handle);
}

void remove_fiber_handle(std::vector<void *> &handles, void *handle) {
    if (!handle)
        return;
    auto it = std::find(handles.begin(), handles.end(), handle);
    if (it != handles.end())
        handles.erase(it);
}

void notify_recv_waiters(channel_state &state) {
    for (channel_waiter *waiter : state.recv_waiters) {
        waiter->ready.store(true, std::memory_order_release);
        waiter->cv.notify_all();
    }
    wake_fiber_handles(state.recv_fiber_wakes);
}

void notify_recv_waiter(channel_state &state) {
    if (!state.recv_waiters.empty()) {
        channel_waiter *waiter = state.recv_waiters.front();
        waiter->ready.store(true, std::memory_order_release);
        waiter->cv.notify_all();
        return;
    }
    if (!state.recv_fiber_wakes.empty())
        event_loop_wake(state.recv_fiber_wakes.front());
}

void notify_send_waiters(channel_state &state) {
    for (channel_waiter *waiter : state.send_waiters) {
        waiter->ready.store(true, std::memory_order_release);
        waiter->cv.notify_all();
    }
    wake_fiber_handles(state.send_fiber_wakes);
}

void notify_send_waiter(channel_state &state) {
    if (!state.send_waiters.empty()) {
        channel_waiter *waiter = state.send_waiters.front();
        waiter->ready.store(true, std::memory_order_release);
        waiter->cv.notify_all();
        return;
    }
    if (!state.send_fiber_wakes.empty())
        event_loop_wake(state.send_fiber_wakes.front());
}

bool channel_can_enqueue_locked(const channel_state &state) {
    if (state.capacity < 0)
        return true;
    if (state.capacity == 0)
        return state.queue.empty() && (!state.recv_waiters.empty() ||
                                       !state.recv_fiber_wakes.empty());
    return state.queue.size() < (size_t)state.capacity;
}

bool channel_has_receiver_locked(const channel_state &state) {
    return !state.recv_waiters.empty() || !state.recv_fiber_wakes.empty();
}

bool channel_can_enqueue_nonblocking_locked(const channel_state &state) {
    if (state.capacity < 0)
        return true;
    if (state.capacity == 0)
        return state.queue.empty() && channel_has_receiver_locked(state);
    return state.queue.size() < (size_t)state.capacity;
}

void remove_waiter(std::vector<channel_waiter *> &waiters,
                   channel_waiter *waiter) {
    std::erase(waiters, waiter);
}

void channel_fiber_sleep(long long ms) {
    if (ms <= 0)
        ms = 1;
    struct value_t *value = newintval(ms);
    struct value_t *sleep_value =
        call_task_builtin(B_task_sleep, {value});
    freeval(value);
    if (!sleep_value)
        return;
    task_ptr task;
    if (get_task_value(sleep_value, task)) {
        struct value_t *result = fiber_await_task(task);
        freeval(result);
    }
    freeval(sleep_value);
}

extern const struct native_type kMessageType;
extern const struct native_type kEndpointType;

void channel_close_state(const std::shared_ptr<channel_state> &state);

bool get_endpoint_state(struct value_t *value,
                        std::shared_ptr<thread_endpoint_state> &state);

bool is_handle_value(struct value_t *value) {
    if (!value || value->type != T_userdata)
        return false;
    struct userdata_value_t *userdata = (struct userdata_value_t *)value;
    return userdata->meta == &kEndpointType;
}

struct value_t *copy_data_value(struct value_t *value,
                                std::unordered_set<const void *> &visiting,
                                std::string &error);

bool validate_data_value(struct value_t *value,
                         std::unordered_set<const void *> &visiting,
                         std::string &error);

struct value_t *copy_data_value(struct value_t *value,
                                std::unordered_set<const void *> &visiting,
                                std::string &error) {
    if (!value) {
        error = "Message payload is null";
        return nullptr;
    }
    if (!validate_data_value(value, visiting, error))
        return nullptr;
    // Containers use copy-on-write payloads, so a validated data value can be
    // shared across threads instead of deep-copied. Mutations detach the
    // payload on the writing side (see ensure_unique_* helpers).
    return dupval(value);
}

bool validate_heap_comparator(struct value_t *value, std::string &error) {
    if (!value || value->type != T_func) {
        error = "heap comparator must be a function";
        return false;
    }
    const struct func_value_t *function =
        (const struct func_value_t *)value;
    if (!function->def || !function->def->code) {
        error = "heap comparator has no function code";
        return false;
    }
    if (!function->def->upvalues.empty()) {
        error = "heap comparator captures a closure";
        return false;
    }
    return true;
}

bool validate_data_value(struct value_t *value,
                         std::unordered_set<const void *> &visiting,
                         std::string &error) {
    if (!value) {
        error = "Message payload is null";
        return false;
    }
    switch (value->type) {
        case T_null:
        case T_bool:
        case T_int:
        case T_float:
        case T_char:
        case T_byte:
        case T_string:
        case T_bytes:
        case T_tensor:
        case T_error:
            return true;
        case T_result: {
            struct result_value_t *result = (struct result_value_t *)value;
            return validate_data_value(
                result->ok ? result->value : result->error, visiting, error);
        }
        case T_list: {
            const void *payload = value_payload(value);
            if (payload && !visiting.insert(payload).second) {
                error = "Message payload contains a cycle";
                return false;
            }
            struct list_value_t *list = (struct list_value_t *)value;
            for (struct value_t *item : list->payload->items) {
                if (!validate_data_value(item, visiting, error)) {
                    if (payload)
                        visiting.erase(payload);
                    return false;
                }
            }
            if (payload)
                visiting.erase(payload);
            return true;
        }
        case T_dict: {
            const void *payload = value_payload(value);
            if (payload && !visiting.insert(payload).second) {
                error = "Message payload contains a cycle";
                return false;
            }
            struct dict_value_t *dict = (struct dict_value_t *)value;
            for (const auto &entry : dict->payload->items) {
                if (!validate_data_value(entry.first, visiting, error) ||
                    !validate_data_value(entry.second, visiting, error)) {
                    if (payload)
                        visiting.erase(payload);
                    return false;
                }
            }
            if (payload)
                visiting.erase(payload);
            return true;
        }
        case T_deque: {
            const void *payload = value_payload(value);
            if (payload && !visiting.insert(payload).second) {
                error = "Message payload contains a cycle";
                return false;
            }
            struct deque_value_t *deque = (struct deque_value_t *)value;
            std::vector<struct value_t *> items;
            deque_items_in_order(deque->payload.get(), items);
            for (struct value_t *item : items) {
                if (!validate_data_value(item, visiting, error)) {
                    if (payload)
                        visiting.erase(payload);
                    return false;
                }
            }
            if (payload)
                visiting.erase(payload);
            return true;
        }
        case T_set: {
            const void *payload = value_payload(value);
            if (payload && !visiting.insert(payload).second) {
                error = "Message payload contains a cycle";
                return false;
            }
            struct set_value_t *set = (struct set_value_t *)value;
            std::vector<struct value_t *> keys;
            set_values_in_order(set->payload.get(), keys);
            for (struct value_t *key : keys) {
                if (!validate_data_value(key, visiting, error)) {
                    if (payload)
                        visiting.erase(payload);
                    return false;
                }
            }
            if (payload)
                visiting.erase(payload);
            return true;
        }
        case T_struct: {
            const void *payload = value_payload(value);
            if (payload && !visiting.insert(payload).second) {
                error = "Message payload contains a cycle";
                return false;
            }
            struct struct_value_t *structure =
                (struct struct_value_t *)value;
            for (struct value_t *field : structure->payload->fields) {
                if (!validate_data_value(field, visiting, error)) {
                    if (payload)
                        visiting.erase(payload);
                    return false;
                }
            }
            if (payload)
                visiting.erase(payload);
            return true;
        }
        case T_enum: {
            const void *payload = value_payload(value);
            if (payload && !visiting.insert(payload).second) {
                error = "Message payload contains a cycle";
                return false;
            }
            struct enum_value_t *enumeration = (struct enum_value_t *)value;
            for (struct value_t *field : enumeration->payload->fields) {
                if (!validate_data_value(field, visiting, error)) {
                    if (payload)
                        visiting.erase(payload);
                    return false;
                }
            }
            if (payload)
                visiting.erase(payload);
            return true;
        }
        case T_heap: {
            const struct heap_value_t *heap =
                (const struct heap_value_t *)value;
            if (!heap->payload) {
                error = "invalid heap value";
                return false;
            }
            if (!validate_heap_comparator(heap->payload->less, error))
                return false;
            std::vector<struct value_t *> items;
            heap_items_level_order(heap->payload.get(), items);
            for (struct value_t *item : items) {
                if (!validate_data_value(item, visiting, error))
                    return false;
            }
            return true;
        }
        case T_func:
            error = "Message payload does not support standalone function "
                    "values";
            return false;
        case T_userdata:
            if (is_ref_like_value(value)) {
                error = std::string(
                            "Message payload cannot contain a ref or weak "
                            "handle; ") +
                        ref_transfer_guidance();
                return false;
            }
            error = std::string("Message payload does not support ") +
                    typename_of(value);
            return false;
        default:
            error = std::string("Message payload does not support ") +
                    typename_of(value);
            return false;
    }
}

struct value_t *copy_handles_value(struct value_t *handles) {
    struct value_t *copy = (struct value_t *)newdictval();
    if (!handles || handles->type != T_dict)
        return copy;
    struct dict_value_t *source = (struct dict_value_t *)handles;
    for (const auto &entry : source->payload->items) {
        dict_append_item((struct dict_value_t *)copy, dupval(entry.first),
                         dupval(entry.second));
    }
    return copy;
}

bool get_message_state(struct value_t *value,
                       std::shared_ptr<message_state> &state) {
    if (!value || value->type != T_userdata)
        return false;
    struct userdata_value_t *userdata = (struct userdata_value_t *)value;
    if (userdata->meta != &kMessageType || !userdata->data)
        return false;
    state = std::static_pointer_cast<message_state>(userdata->data);
    return true;
}

struct value_t *new_message_value(std::shared_ptr<message_state> state) {
    return newuserdataval(&kMessageType, std::move(state));
}

std::string message_describe(const void *) {
    return "<thread_message>";
}

struct value_t *message_get_field(void *data, const char *name) {
    message_state *state = static_cast<message_state *>(data);
    if (!state || !name) {
        yyerror("thread.Message has no such field");
        return nullptr;
    }
    if (std::strcmp(name, "payload") == 0)
        return dupval(state->payload);
    if (std::strcmp(name, "handles") == 0)
        return copy_handles_value(state->handles);
    yyerror("thread.Message has no field %s", name);
    return nullptr;
}

void message_for_each_child(
    const void *data,
    const std::function<void(const struct value_t *child)> &visit) {
    const message_state *state = static_cast<const message_state *>(data);
    if (!state)
        return;
    if (state->payload)
        visit(state->payload);
    if (state->handles)
        visit(state->handles);
}

const struct native_type kMessageType = {
    "thread_message",
    message_describe,
    nullptr,
    message_get_field,
    nullptr,
    message_for_each_child,
};

struct value_t *channel_send_value(
    const std::shared_ptr<channel_state> &state, struct value_t *message,
    bool blocking, long long timeout_ms) {
    std::shared_ptr<message_state> message_data;
    if (!get_message_state(message, message_data)) {
        yyerror("std.thread.Channel.send expects a Message");
        return nullptr;
    }

    if (blocking && fiber_in_fiber()) {
        const auto start = std::chrono::steady_clock::now();
        void *wake_handle = event_loop_wake_handle();
        auto ready = [state] {
            std::lock_guard<std::mutex> lock(state->mutex);
            return state->closed || channel_can_enqueue_locked(*state);
        };
        for (;;) {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->closed) {
                    yyerror("thread.closed: channel is closed");
                    return nullptr;
                }
                if (channel_can_enqueue_locked(*state)) {
                    state->queue.push_back(dupval(message));
                    ++state->total_sends;
                    notify_recv_waiter(*state);
                    state->cv.notify_all();
                    return newnull();
                }
                add_fiber_handle(state->send_fiber_wakes, wake_handle);
            }
            if (g_interrupted) {
                std::lock_guard<std::mutex> lock(state->mutex);
                remove_fiber_handle(state->send_fiber_wakes, wake_handle);
                return nullptr;
            }
            long long remaining = 0;
            if (timeout_ms > 0) {
                const long long elapsed =
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - start)
                        .count();
                remaining = timeout_ms - elapsed;
                if (remaining <= 0) {
                    std::lock_guard<std::mutex> lock(state->mutex);
                    remove_fiber_handle(state->send_fiber_wakes, wake_handle);
                    ++state->send_timeouts;
                    yyerror("thread.timeout: channel send timed out");
                    return nullptr;
                }
            }
            bool alive = true;
            if (wake_handle) {
                alive = fiber_wait_for(ready, remaining);
            } else {
                channel_fiber_sleep(1);
            }
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                remove_fiber_handle(state->send_fiber_wakes, wake_handle);
            }
            if (!alive)
                return nullptr;
        }
    }

    std::unique_lock<std::mutex> lock(state->mutex);
    channel_waiter waiter;
    if (blocking) {
        /* NOTE: this blocks the current OS thread.  The fiber-aware
         * transport will replace this with a task wait. */
        state->send_waiters.push_back(&waiter);
        auto ready = [&state] {
            return state->closed || channel_can_enqueue_locked(*state);
        };
        bool signaled = true;
        if (timeout_ms > 0) {
            signaled = waiter.cv.wait_for(
                lock, std::chrono::milliseconds(timeout_ms), ready);
        } else {
            waiter.cv.wait(lock, ready);
        }
        remove_waiter(state->send_waiters, &waiter);
        if (!signaled && !ready()) {
            ++state->send_timeouts;
            yyerror("thread.timeout: channel send timed out");
            return nullptr;
        }
    } else if (state->closed ||
               !channel_can_enqueue_nonblocking_locked(*state)) {
        return newboolval(false);
    }

    if (state->closed) {
        yyerror("thread.closed: channel is closed");
        return nullptr;
    }
    state->queue.push_back(dupval(message));
    ++state->total_sends;
    notify_recv_waiter(*state);
    state->cv.notify_all();
    return blocking ? newnull() : newboolval(true);
}

struct value_t *channel_recv_value_status(
    const std::shared_ptr<channel_state> &state, long long timeout_ms,
    channel_recv_result &result) {
    result = channel_recv_result::closed;
    if (fiber_in_fiber()) {
        const auto start = std::chrono::steady_clock::now();
        void *wake_handle = event_loop_wake_handle();
        auto ready = [state] {
            std::lock_guard<std::mutex> lock(state->mutex);
            return state->closed || !state->queue.empty();
        };
        for (;;) {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (!state->queue.empty()) {
                    result = channel_recv_result::message;
                    struct value_t *message = state->queue.front();
                    state->queue.pop_front();
                    ++state->total_recvs;
                    notify_send_waiter(*state);
                    return message;
                }
                if (state->closed)
                    return newnull();
                add_fiber_handle(state->recv_fiber_wakes, wake_handle);
                if (state->capacity == 0)
                    notify_send_waiter(*state);
            }
            if (g_interrupted) {
                std::lock_guard<std::mutex> lock(state->mutex);
                remove_fiber_handle(state->recv_fiber_wakes, wake_handle);
                return nullptr;
            }
            long long remaining = 0;
            if (timeout_ms > 0) {
                const long long elapsed =
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - start)
                        .count();
                remaining = timeout_ms - elapsed;
                if (remaining <= 0) {
                    std::lock_guard<std::mutex> lock(state->mutex);
                    remove_fiber_handle(state->recv_fiber_wakes, wake_handle);
                    ++state->recv_timeouts;
                    result = channel_recv_result::timeout;
                    return nullptr;
                }
            }
            bool alive = true;
            if (wake_handle) {
                alive = fiber_wait_for(ready, remaining);
            } else {
                channel_fiber_sleep(1);
            }
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                remove_fiber_handle(state->recv_fiber_wakes, wake_handle);
            }
            if (!alive)
                return nullptr;
        }
    }

    std::unique_lock<std::mutex> lock(state->mutex);
    if (state->queue.empty() && !state->closed) {
        channel_waiter waiter;
        state->recv_waiters.push_back(&waiter);
        if (state->capacity == 0)
            notify_send_waiter(*state);
        auto ready = [&state] {
            return state->closed || !state->queue.empty();
        };
        bool signaled = true;
        if (timeout_ms > 0) {
            signaled = waiter.cv.wait_for(
                lock, std::chrono::milliseconds(timeout_ms), ready);
        } else {
            waiter.cv.wait(lock, ready);
        }
        remove_waiter(state->recv_waiters, &waiter);
        if (!signaled && state->queue.empty()) {
            ++state->recv_timeouts;
            result = channel_recv_result::timeout;
            return nullptr;
        }
    }
    if (state->queue.empty())
        return newnull();
    result = channel_recv_result::message;
    struct value_t *message = state->queue.front();
    state->queue.pop_front();
    ++state->total_recvs;
    notify_send_waiter(*state);
    return message;
}

struct value_t *channel_recv_value(
    const std::shared_ptr<channel_state> &state, long long timeout_ms) {
    channel_recv_result result = channel_recv_result::closed;
    struct value_t *message =
        channel_recv_value_status(state, timeout_ms, result);
    if (result == channel_recv_result::timeout) {
        yyerror("std.thread.Channel.recv timed out");
        return nullptr;
    }
    return message;
}

struct value_t *channel_try_recv_value(
    const std::shared_ptr<channel_state> &state) {
    std::unique_lock<std::mutex> lock(state->mutex);
    struct value_t *result = (struct value_t *)newdictval();
    struct dict_value_t *dict = (struct dict_value_t *)result;
    if (!state->queue.empty()) {
        struct value_t *message = state->queue.front();
        state->queue.pop_front();
        ++state->total_recvs;
        notify_send_waiter(*state);
        dict_append_item(dict, newstrval("ok"), newboolval(true));
        dict_append_item(dict, newstrval("closed"),
                         newboolval(state->closed));
        dict_append_item(dict, newstrval("value"), message);
        return result;
    }
    dict_append_item(dict, newstrval("ok"), newboolval(false));
    dict_append_item(dict, newstrval("closed"),
                     newboolval(state->closed));
    return result;
}

bool collect_endpoints(
    struct value_t *value,
    std::vector<std::shared_ptr<thread_endpoint_state>> &endpoints,
    std::string &error) {
    if (!value || value->type != T_list) {
        error = "expected a list of thread endpoints";
        return false;
    }
    struct list_value_t *list = (struct list_value_t *)value;
    for (struct value_t *item : list->payload->items) {
        std::shared_ptr<thread_endpoint_state> endpoint;
        if (!get_endpoint_state(item, endpoint)) {
            error = "expected a list of thread endpoints";
            return false;
        }
        endpoints.push_back(std::move(endpoint));
    }
    if (endpoints.empty()) {
        error = "endpoint list must not be empty";
        return false;
    }
    return true;
}

std::vector<std::shared_ptr<channel_state>> endpoint_in_lanes(
    const std::vector<std::shared_ptr<thread_endpoint_state>> &endpoints) {
    std::vector<std::shared_ptr<channel_state>> lanes;
    lanes.reserve(endpoints.size());
    for (const auto &endpoint : endpoints)
        lanes.push_back(endpoint->in());
    return lanes;
}

std::vector<std::shared_ptr<channel_state>> endpoint_out_lanes(
    const std::vector<std::shared_ptr<thread_endpoint_state>> &endpoints) {
    std::vector<std::shared_ptr<channel_state>> lanes;
    lanes.reserve(endpoints.size());
    for (const auto &endpoint : endpoints)
        lanes.push_back(endpoint->out());
    return lanes;
}

void unregister_select_waiter(
    const std::vector<std::shared_ptr<channel_state>> &channels,
    channel_waiter *waiter) {
    for (const auto &channel : channels) {
        std::lock_guard<std::mutex> lock(channel->mutex);
        remove_waiter(channel->recv_waiters, waiter);
    }
}

void register_select_fiber_wakes(
    const std::vector<std::shared_ptr<channel_state>> &channels,
    void *handle) {
    if (!handle)
        return;
    for (const auto &channel : channels) {
        std::lock_guard<std::mutex> lock(channel->mutex);
        add_fiber_handle(channel->recv_fiber_wakes, handle);
        if (channel->capacity == 0)
            notify_send_waiter(*channel);
    }
}

void unregister_select_fiber_wakes(
    const std::vector<std::shared_ptr<channel_state>> &channels,
    void *handle) {
    if (!handle)
        return;
    for (const auto &channel : channels) {
        std::lock_guard<std::mutex> lock(channel->mutex);
        remove_fiber_handle(channel->recv_fiber_wakes, handle);
    }
}

struct value_t *select_value_result(size_t index, struct value_t *message) {
    struct value_t *result = (struct value_t *)newdictval();
    dict_append_item((struct dict_value_t *)result, newstrval("index"),
                     newintval((long long)index));
    dict_append_item((struct dict_value_t *)result, newstrval("value"),
                     message);
    return result;
}

struct value_t *select_closed_result(size_t index) {
    struct value_t *result = (struct value_t *)newdictval();
    dict_append_item((struct dict_value_t *)result, newstrval("index"),
                     newintval((long long)index));
    dict_append_item((struct dict_value_t *)result, newstrval("closed"),
                     newboolval(true));
    return result;
}

struct value_t *select_timeout_result() {
    struct value_t *result = (struct value_t *)newdictval();
    dict_append_item((struct dict_value_t *)result, newstrval("index"),
                     newintval(-1));
    dict_append_item((struct dict_value_t *)result, newstrval("timeout"),
                     newboolval(true));
    return result;
}

/* Poll the channels without registering a waiter. */
struct value_t *select_poll(
    const std::vector<std::shared_ptr<channel_state>> &channels,
    size_t start) {
    const size_t count = channels.size();
    for (size_t k = 0; k < count; ++k) {
        size_t i = (start + k) % count;
        struct value_t *message = nullptr;
        bool closed = false;
        {
            std::lock_guard<std::mutex> lock(channels[i]->mutex);
            if (!channels[i]->queue.empty()) {
                message = channels[i]->queue.front();
                channels[i]->queue.pop_front();
                ++channels[i]->total_recvs;
                notify_send_waiter(*channels[i]);
            } else if (channels[i]->closed) {
                closed = true;
            }
        }
        if (message)
            return select_value_result(i, message);
        if (closed)
            return select_closed_result(i);
    }
    return nullptr;
}

struct value_t *channel_select(
    const std::vector<std::shared_ptr<channel_state>> &channels,
    long long timeout_ms) {
    static thread_local size_t cursor = 0;
    const size_t count = channels.size();
    const size_t start = cursor++ % count;
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(
                              timeout_ms > 0 ? timeout_ms : 0);

    if (fiber_in_fiber()) {
        void *wake_handle = event_loop_wake_handle();
        auto ready = [channels] {
            for (const auto &channel : channels) {
                std::lock_guard<std::mutex> lock(channel->mutex);
                if (!channel->queue.empty() || channel->closed)
                    return true;
            }
            return false;
        };
        for (;;) {
            if (struct value_t *ready_value = select_poll(channels, start))
                return ready_value;
            if (g_interrupted)
                return nullptr;
            long long remaining = 0;
            if (timeout_ms > 0) {
                const auto now = std::chrono::steady_clock::now();
                if (now >= deadline)
                    return select_timeout_result();
                remaining =
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        deadline - now).count();
                if (remaining <= 0)
                    remaining = 1;
            }
            bool alive = true;
            if (wake_handle) {
                register_select_fiber_wakes(channels, wake_handle);
                alive = fiber_wait_for(ready, remaining);
                unregister_select_fiber_wakes(channels, wake_handle);
            } else {
                channel_fiber_sleep(1);
            }
            if (!alive)
                return nullptr;
        }
    }

    for (;;) {
        if (struct value_t *ready = select_poll(channels, start))
            return ready;
        if (timeout_ms > 0 &&
            std::chrono::steady_clock::now() >= deadline)
            return select_timeout_result();

        channel_waiter waiter;
        for (const auto &channel : channels) {
            std::lock_guard<std::mutex> lock(channel->mutex);
            channel->recv_waiters.push_back(&waiter);
            if (channel->capacity == 0)
                notify_send_waiter(*channel);
        }

        if (struct value_t *ready = select_poll(channels, start)) {
            unregister_select_waiter(channels, &waiter);
            return ready;
        }

        std::mutex wait_mutex;
        std::unique_lock<std::mutex> wait_lock(wait_mutex);
        if (timeout_ms > 0) {
            waiter.cv.wait_until(wait_lock, deadline, [&waiter] {
                return waiter.ready.load(std::memory_order_acquire);
            });
        } else {
            waiter.cv.wait(wait_lock, [&waiter] {
                return waiter.ready.load(std::memory_order_acquire);
            });
        }
        wait_lock.unlock();
        unregister_select_waiter(channels, &waiter);
    }
}




std::string endpoint_describe(const void *) {
    return "<thread_endpoint>";
}

struct value_t *new_endpoint_value(
    std::shared_ptr<thread_endpoint_state> state) {
    return newuserdataval(&kEndpointType, std::move(state));
}

struct value_t *endpoint_get_field(void *data, const char *name) {
    thread_endpoint_state *raw = static_cast<thread_endpoint_state *>(data);
    if (!raw || !name) {
        yyerror("std.thread.Endpoint has no such field");
        return nullptr;
    }
    std::shared_ptr<thread_endpoint_state> endpoint = raw->shared_from_this();

    if (std::strcmp(name, "send") == 0) {
        return newnativeval(
            [endpoint](const std::vector<struct value_t *> &args) {
                if (args.size() != 1) {
                    yyerror("Endpoint.send expects 1 argument");
                    return (struct value_t *)nullptr;
                }
                return channel_send_value(endpoint->out(), args[0], true, 0);
            },
            endpoint);
    }
    if (std::strcmp(name, "try_send") == 0) {
        return newnativeval(
            [endpoint](const std::vector<struct value_t *> &args) {
                if (args.size() != 1) {
                    yyerror("Endpoint.try_send expects 1 argument");
                    return (struct value_t *)nullptr;
                }
                return channel_send_value(endpoint->out(), args[0], false);
            },
            endpoint);
    }
    if (std::strcmp(name, "recv") == 0) {
        return newnativeval(
            [endpoint](const std::vector<struct value_t *> &args) {
                long long timeout_ms = 0;
                if (args.size() > 1) {
                    yyerror("Endpoint.recv expects 0 or 1 argument");
                    return (struct value_t *)nullptr;
                }
                if (args.size() == 1) {
                    if (args[0]->type != T_int ||
                        ((struct int_value_t *)args[0])->value < 0) {
                        yyerror("Endpoint.recv timeout must be a "
                                "non-negative integer");
                        return (struct value_t *)nullptr;
                    }
                    timeout_ms = ((struct int_value_t *)args[0])->value;
                }
                return channel_recv_value(endpoint->in(), timeout_ms);
            },
            endpoint);
    }
    if (std::strcmp(name, "try_recv") == 0) {
        return newnativeval(
            [endpoint](const std::vector<struct value_t *> &args) {
                if (!args.empty()) {
                    yyerror("Endpoint.try_recv expects no arguments");
                    return (struct value_t *)nullptr;
                }
                return channel_try_recv_value(endpoint->in());
            },
            endpoint);
    }
    if (std::strcmp(name, "close_send") == 0) {
        return newnativeval(
            [endpoint](const std::vector<struct value_t *> &args) {
                if (!args.empty()) {
                    yyerror("Endpoint.close_send expects no arguments");
                    return (struct value_t *)nullptr;
                }
                channel_close_state(endpoint->out());
                return newnull();
            },
            endpoint);
    }
    if (std::strcmp(name, "close_recv") == 0) {
        return newnativeval(
            [endpoint](const std::vector<struct value_t *> &args) {
                if (!args.empty()) {
                    yyerror("Endpoint.close_recv expects no arguments");
                    return (struct value_t *)nullptr;
                }
                channel_close_state(endpoint->in());
                return newnull();
            },
            endpoint);
    }
    if (std::strcmp(name, "close") == 0) {
        return newnativeval(
            [endpoint](const std::vector<struct value_t *> &args) {
                if (!args.empty()) {
                    yyerror("Endpoint.close expects no arguments");
                    return (struct value_t *)nullptr;
                }
                channel_close_state(endpoint->out());
                channel_close_state(endpoint->in());
                return newnull();
            },
            endpoint);
    }
    if (std::strcmp(name, "child") == 0 ||
        std::strcmp(name, "peer") == 0) {
        std::shared_ptr<thread_endpoint_state> peer = make_endpoint_state();
        peer->pair = endpoint->pair;
        peer->parent = !endpoint->parent;
        return new_endpoint_value(std::move(peer));
    }
    if (std::strcmp(name, "closed") == 0 ||
        std::strcmp(name, "send_closed") == 0 ||
        std::strcmp(name, "recv_closed") == 0) {
        bool out_closed = false;
        bool in_closed = false;
        {
            std::lock_guard<std::mutex> lock(endpoint->out()->mutex);
            out_closed = endpoint->out()->closed;
        }
        {
            std::lock_guard<std::mutex> lock(endpoint->in()->mutex);
            in_closed = endpoint->in()->closed;
        }
        if (std::strcmp(name, "send_closed") == 0)
            return newboolval(out_closed);
        if (std::strcmp(name, "recv_closed") == 0)
            return newboolval(in_closed);
        return newboolval(out_closed || in_closed);
    }
    /* Send-side statistics follow the out lane; receive-side statistics
     * follow the in lane. */
    if (std::strcmp(name, "capacity") == 0)
        return newintval(endpoint->out()->capacity);
    if (std::strcmp(name, "length") == 0) {
        std::lock_guard<std::mutex> lock(endpoint->out()->mutex);
        return newintval((long long)endpoint->out()->queue.size());
    }
    if (std::strcmp(name, "waiters") == 0 ||
        std::strcmp(name, "send_waiters") == 0 ||
        std::strcmp(name, "recv_waiters") == 0) {
        long long count = 0;
        if (std::strcmp(name, "recv_waiters") != 0) {
            std::lock_guard<std::mutex> lock(endpoint->out()->mutex);
            count += (long long)(endpoint->out()->send_waiters.size() +
                                 endpoint->out()->send_fiber_wakes.size());
        }
        if (std::strcmp(name, "send_waiters") != 0) {
            std::lock_guard<std::mutex> lock(endpoint->in()->mutex);
            count += (long long)(endpoint->in()->recv_waiters.size() +
                                 endpoint->in()->recv_fiber_wakes.size());
        }
        return newintval(count);
    }
    if (std::strcmp(name, "total_sends") == 0 ||
        std::strcmp(name, "send_timeouts") == 0) {
        std::lock_guard<std::mutex> lock(endpoint->out()->mutex);
        return newintval(std::strcmp(name, "total_sends") == 0
                             ? endpoint->out()->total_sends
                             : endpoint->out()->send_timeouts);
    }
    if (std::strcmp(name, "total_recvs") == 0 ||
        std::strcmp(name, "recv_timeouts") == 0) {
        std::lock_guard<std::mutex> lock(endpoint->in()->mutex);
        return newintval(std::strcmp(name, "total_recvs") == 0
                             ? endpoint->in()->total_recvs
                             : endpoint->in()->recv_timeouts);
    }
    if (std::strcmp(name, "stats") == 0) {
        bool out_closed = false;
        bool in_closed = false;
        long long out_length = 0;
        long long out_sends = 0;
        long long out_timeouts = 0;
        long long out_waiters = 0;
        long long in_recvs = 0;
        long long in_timeouts = 0;
        long long in_waiters = 0;
        {
            std::lock_guard<std::mutex> lock(endpoint->out()->mutex);
            out_closed = endpoint->out()->closed;
            out_length = (long long)endpoint->out()->queue.size();
            out_sends = endpoint->out()->total_sends;
            out_timeouts = endpoint->out()->send_timeouts;
            out_waiters = (long long)(endpoint->out()->send_waiters.size() +
                                      endpoint->out()->send_fiber_wakes.size());
        }
        {
            std::lock_guard<std::mutex> lock(endpoint->in()->mutex);
            in_closed = endpoint->in()->closed;
            in_recvs = endpoint->in()->total_recvs;
            in_timeouts = endpoint->in()->recv_timeouts;
            in_waiters = (long long)(endpoint->in()->recv_waiters.size() +
                                     endpoint->in()->recv_fiber_wakes.size());
        }
        struct value_t *result = (struct value_t *)newdictval();
        struct dict_value_t *dict = (struct dict_value_t *)result;
        dict_append_item(dict, newstrval("capacity"),
                         newintval(endpoint->out()->capacity));
        dict_append_item(dict, newstrval("length"), newintval(out_length));
        dict_append_item(dict, newstrval("closed"),
                         newboolval(out_closed || in_closed));
        dict_append_item(dict, newstrval("send_closed"),
                         newboolval(out_closed));
        dict_append_item(dict, newstrval("recv_closed"),
                         newboolval(in_closed));
        dict_append_item(dict, newstrval("waiters"),
                         newintval(out_waiters + in_waiters));
        dict_append_item(dict, newstrval("send_waiters"),
                         newintval(out_waiters));
        dict_append_item(dict, newstrval("recv_waiters"),
                         newintval(in_waiters));
        dict_append_item(dict, newstrval("total_sends"), newintval(out_sends));
        dict_append_item(dict, newstrval("total_recvs"), newintval(in_recvs));
        dict_append_item(dict, newstrval("send_timeouts"),
                         newintval(out_timeouts));
        dict_append_item(dict, newstrval("recv_timeouts"),
                         newintval(in_timeouts));
        return result;
    }

    yyerror("std.thread.Endpoint has no field %s", name);
    return nullptr;
}

const struct native_type kEndpointType = {
    "thread_endpoint",
    endpoint_describe,
    nullptr,
    endpoint_get_field,
    nullptr,
    nullptr,
    nullptr, nullptr, nullptr,
    &kEndpointCapability,
    nullptr,
};

bool make_endpoint_link(long long capacity, endpoint_link &link) {
    if (capacity < -1) {
        yyerror("std.thread.Channel capacity must be >= 0 or -1");
        return false;
    }
    std::shared_ptr<endpoint_pair_state> pair = make_endpoint_pair(capacity);
    link.parent = make_endpoint_state();
    link.parent->pair = pair;
    link.parent->parent = true;
    link.child = make_endpoint_state();
    link.child->pair = pair;
    link.child->parent = false;
    return true;
}

struct value_t *endpoint_pair_value(long long capacity) {
    endpoint_link link;
    if (!make_endpoint_link(capacity, link))
        return nullptr;
    struct value_t *result = (struct value_t *)newtupleval();
    struct list_value_t *tuple = (struct list_value_t *)result;
    tuple->payload->items.push_back(new_endpoint_value(std::move(link.parent)));
    tuple->payload->items.push_back(new_endpoint_value(std::move(link.child)));
    return result;
}

bool get_endpoint_state(struct value_t *value,
                        std::shared_ptr<thread_endpoint_state> &state) {
    if (!value || value->type != T_userdata)
        return false;
    struct userdata_value_t *userdata = (struct userdata_value_t *)value;
    if (userdata->meta != &kEndpointType || !userdata->data)
        return false;
    state = std::static_pointer_cast<thread_endpoint_state>(userdata->data);
    return true;
}


/* ------------------------------------------------------------------ */
/* Thread pool                                                         */
/* ------------------------------------------------------------------ */

enum class push_result {
    sent,
    full,
    closed,
};

push_result channel_push_impl(const std::shared_ptr<channel_state> &state,
                              struct value_t *message) {
    if (!state || !message)
        return push_result::closed;
    std::lock_guard<std::mutex> lock(state->mutex);
    if (state->closed)
        return push_result::closed;
    if (state->capacity >= 0 &&
        state->queue.size() >= (size_t)state->capacity)
        return push_result::full;
    state->queue.push_back(dupval(message));
    ++state->total_sends;
    notify_recv_waiter(*state);
    state->cv.notify_all();
    return push_result::sent;
}

bool channel_try_push(const std::shared_ptr<channel_state> &state,
                      struct value_t *message) {
    return channel_push_impl(state, message) == push_result::sent;
}

void channel_close_state(const std::shared_ptr<channel_state> &state) {
    if (!state)
        return;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->closed = true;
        notify_recv_waiters(*state);
        notify_send_waiters(*state);
    }
    state->cv.notify_all();
}

struct value_t *channel_try_broadcast(
    const std::vector<std::shared_ptr<channel_state>> &channels,
    struct value_t *message) {
    std::shared_ptr<message_state> message_data;
    if (!get_message_state(message, message_data)) {
        yyerror("std.thread.try_broadcast expects a Message");
        return nullptr;
    }
    struct value_t *result = (struct value_t *)newdictval();
    struct dict_value_t *dict = (struct dict_value_t *)result;
    struct value_t *sent = (struct value_t *)newlistval();
    struct value_t *full = (struct value_t *)newlistval();
    struct value_t *closed = (struct value_t *)newlistval();
    for (size_t i = 0; i < channels.size(); ++i) {
        push_result outcome = channel_push_impl(channels[i], message);
        struct value_t *index = newintval((long long)i);
        if (outcome == push_result::sent)
            ((struct list_value_t *)sent)->payload->items.push_back(index);
        else if (outcome == push_result::full)
            ((struct list_value_t *)full)->payload->items.push_back(index);
        else
            ((struct list_value_t *)closed)->payload->items.push_back(index);
    }
    dict_append_item(dict, newstrval("sent"), sent);
    dict_append_item(dict, newstrval("full"), full);
    dict_append_item(dict, newstrval("closed"), closed);
    return result;
}

struct value_t *channel_broadcast(
    const std::vector<std::shared_ptr<channel_state>> &channels,
    struct value_t *message) {
    for (const auto &channel : channels) {
        struct value_t *result =
            channel_send_value(channel, message, true);
        if (!result)
            return nullptr;
        freeval(result);
    }
    return newnull();
}


struct value_t *make_message_owned(struct value_t *payload,
                                   struct value_t *handles) {
    std::shared_ptr<message_state> state = make_message_state();
    state->payload = payload;
    state->handles = handles ? handles : (struct value_t *)newdictval();
    return new_message_value(std::move(state));
}

void dict_set_owned(struct value_t *dict, const char *key,
                    struct value_t *value) {
    if (!dict || dict->type != T_dict)
        return;
    struct dict_value_t *object = (struct dict_value_t *)dict;
    for (auto &entry : object->payload->items) {
        if (entry.first->type == T_string &&
            std::strcmp(((struct string_value_t *)entry.first)->value,
                        key) == 0) {
            freeval(entry.second);
            entry.second = value;
            return;
        }
    }
    dict_append_item(object, newstrval(key), value);
}

struct value_t *dict_get_handle(struct value_t *dict, const char *key) {
    if (!dict || dict->type != T_dict)
        return nullptr;
    struct dict_value_t *object = (struct dict_value_t *)dict;
    for (const auto &entry : object->payload->items) {
        if (entry.first->type == T_string &&
            std::strcmp(((struct string_value_t *)entry.first)->value,
                        key) == 0)
            return entry.second;
    }
    return nullptr;
}

/* ------------------------------------------------------------------ */
/* Messages and channels                                               */
/* ------------------------------------------------------------------ */

struct value_t *thread_message_from(const std::vector<struct value_t *> &args) {
    if (args.empty() || args.size() > 2) {
        yyerror("std.thread.Message.from expects payload and optional handles");
        return nullptr;
    }
    std::unordered_set<const void *> visiting;
    std::string error;
    if (!validate_data_value(args[0], visiting, error)) {
        yyerror("%s", error.c_str());
        return nullptr;
    }
    struct value_t *payload = dupval(args[0]);

    struct value_t *handles = (struct value_t *)newdictval();
    if (args.size() == 2) {
        if (args[1]->type != T_dict) {
            freeval(payload);
            freeval(handles);
            yyerror("std.thread.Message.from handles must be a dict");
            return nullptr;
        }
        struct dict_value_t *source = (struct dict_value_t *)args[1];
        for (const auto &entry : source->payload->items) {
            if (entry.first->type != T_string ||
                !is_handle_value(entry.second)) {
                freeval(payload);
                freeval(handles);
                yyerror("Message handles must map strings to thread handles");
                return nullptr;
            }
            dict_append_item((struct dict_value_t *)handles,
                             dupval(entry.first), dupval(entry.second));
        }
    }

    std::shared_ptr<message_state> state = make_message_state();
    state->payload = payload;
    state->handles = handles;
    return new_message_value(std::move(state));
}

struct value_t *thread_channel(long long capacity) {
    return endpoint_pair_value(capacity);
}


} // namespace thread_internal
} // namespace ski

using namespace ski::thread_internal;

namespace {
thread_local std::unique_ptr<eval_context> worker_runtime_context;
thread_local ski_context worker_runtime_hooks;
}

bool thread_worker_begin(bool worker_vm, std::string &error) {
    thread_runtime_enter();
    (void)error;
    worker_runtime_hooks.call = pool_worker_call;
    worker_runtime_hooks.call_builtin = pool_worker_call_builtin;
    worker_runtime_hooks.call_builtin_raw = pool_worker_call_builtin_raw;
    worker_runtime_hooks.error = runtime_error_report;
#ifdef SKI_ENABLE_FFI
    worker_runtime_hooks.drain_background = ffi::background_drain;
#else
    worker_runtime_hooks.drain_background = nullptr;
#endif
    ski::native_async::install(&worker_runtime_hooks);
    ski_context_set(&worker_runtime_hooks);
    ski_vm_set_enabled(worker_vm);
    g_interactive = false;
    g_show_prompt = false;
    worker_runtime_context = std::make_unique<eval_context>();
    set_active_eval_context(worker_runtime_context.get());
    initscope();
    package_install_default_std();
    eval_begin_root_defers();
    return true;
}

void thread_worker_end() {
    eval_run_root_defers();
    fiber_disable_generator_warnings();
#ifdef SKI_ENABLE_FFI
    ffi::background_discard_owned();
#endif
    task_shutdown();
    fiber_shutdown();
    event_loop_shutdown();
    ast_thread_shutdown();
    ref_shutdown();
    ski_vm_stats_merge_thread();
    ski_vm_shutdown();
    set_active_eval_context(nullptr);
    ski_context_set(nullptr);
    worker_runtime_context.reset();
    package_clear_import_seeds();
    value_runtime_thread_shutdown();
    thread_runtime_leave();
}

struct value_t *call_thread_channel_builtin(
    int functype, const std::vector<struct value_t *> &args) {
    switch (functype) {
        case B_thread_message_from:
            return thread_message_from(args);
        case B_thread_channel: {
            if (args.size() != 1 || args[0]->type != T_int) {
                yyerror("std.thread.Channel expects a capacity integer");
                return nullptr;
            }
            return thread_channel(((int_value_t *)args[0])->value);
        }
        case B_thread_unbounded_channel:
            if (!args.empty()) {
                yyerror("std.thread.Channel.unbounded expects no arguments");
                return nullptr;
            }
            return thread_channel(-1);
        case B_thread_pool:
            return thread_pool(args);
        case B_thread_spawn:
            return thread_spawn(args);
        case B_thread_spawn_script:
            return thread_spawn_script(args);
        case B_thread_spawn_source:
            return thread_spawn_source(args);
        case B_thread_spawn_function:
            return thread_spawn_function(args);
        case B_entry_encode:
            return entry_encode(args);
        case B_thread_spawn_entry:
            return thread_spawn_entry(args);
        case B_thread_select: {
            if (args.empty() || args.size() > 2) {
                yyerror("std.thread.select expects endpoints and optional "
                        "timeout");
                return nullptr;
            }
            long long timeout_ms = 0;
            if (args.size() == 2) {
                if (args[1]->type != T_int ||
                    ((int_value_t *)args[1])->value < 0) {
                    yyerror("std.thread.select timeout must be a "
                            "non-negative integer");
                    return nullptr;
                }
                timeout_ms = ((int_value_t *)args[1])->value;
            }
            std::vector<std::shared_ptr<thread_endpoint_state>> endpoints;
            std::string error;
            if (!collect_endpoints(args[0], endpoints, error)) {
                yyerror("std.thread.select: %s", error.c_str());
                return nullptr;
            }
            return channel_select(endpoint_in_lanes(endpoints), timeout_ms);
        }
        case B_thread_try_broadcast:
        case B_thread_broadcast: {
            if (args.size() != 2) {
                yyerror("std.thread.broadcast expects endpoints and Message");
                return nullptr;
            }
            std::vector<std::shared_ptr<thread_endpoint_state>> endpoints;
            std::string error;
            if (!collect_endpoints(args[0], endpoints, error)) {
                yyerror("std.thread.broadcast: %s", error.c_str());
                return nullptr;
            }
            std::vector<std::shared_ptr<channel_state>> lanes =
                endpoint_out_lanes(endpoints);
            if (functype == B_thread_try_broadcast)
                return channel_try_broadcast(lanes, args[1]);
            return channel_broadcast(lanes, args[1]);
        }
        case B_thread_duplex:
            yyerror("std.thread.duplex was removed; use std.thread.Channel");
            return nullptr;
        case B_thread_spawn_with_channel:
        case B_thread_spawn_script_with_channel:
            yyerror("std.thread.spawn_script_with_channel was removed; use "
                    "std.thread.spawn_script with {\"channel\": capacity}");
            return nullptr;
        case B_thread_spawn_with_duplex:
        case B_thread_spawn_script_with_duplex:
            yyerror("std.thread.spawn_script_with_duplex was removed; use "
                    "std.thread.spawn_script with {\"channel\": capacity}");
            return nullptr;
        case B_thread_debug_counts:
            return thread_debug_counts(args);
        case B_thread_collect:
            return thread_collect(args);
        case B_thread_capabilities:
            yyerror("std.thread.capabilities was removed; use "
                    "std.sys.capabilities");
            return nullptr;
        default:
            yyerror("unknown thread function");
            return nullptr;
    }
}

const struct native_type *thread_message_native_type() {
    return &kMessageType;
}

const struct native_type *thread_endpoint_native_type() {
    return &kEndpointType;
}
