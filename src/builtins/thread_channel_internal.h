#ifndef SKI_THREAD_CHANNEL_INTERNAL_H
#define SKI_THREAD_CHANNEL_INTERNAL_H

#include "valuetype.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

struct message_state {
    struct value_t *payload = nullptr;
    struct value_t *handles = nullptr;
    std::shared_ptr<std::atomic<bool>> canceled;

    ~message_state();
};

struct channel_waiter {
    std::condition_variable cv;
    std::atomic<bool> ready{false};
};

struct channel_state : std::enable_shared_from_this<channel_state> {
    explicit channel_state(long long cap) : capacity(cap) {}

    std::mutex mutex;
    std::condition_variable cv;
    std::deque<struct value_t *> queue;
    std::vector<channel_waiter *> recv_waiters;
    std::vector<channel_waiter *> send_waiters;
    std::vector<void *> recv_fiber_wakes;
    std::vector<void *> send_fiber_wakes;
    long long capacity = 0;
    bool closed = false;
    long long total_sends = 0;
    long long total_recvs = 0;
    long long send_timeouts = 0;
    long long recv_timeouts = 0;

    ~channel_state();
};

struct endpoint_pair_state {
    std::shared_ptr<channel_state> parent_to_child;
    std::shared_ptr<channel_state> child_to_parent;
};

struct thread_endpoint_state
    : std::enable_shared_from_this<thread_endpoint_state> {
    std::shared_ptr<endpoint_pair_state> pair;
    bool parent = true;

    const std::shared_ptr<channel_state> &out() const {
        return parent ? pair->parent_to_child : pair->child_to_parent;
    }
    const std::shared_ptr<channel_state> &in() const {
        return parent ? pair->child_to_parent : pair->parent_to_child;
    }
};

const struct native_type *thread_message_native_type();
const struct native_type *thread_endpoint_native_type();

void thread_runtime_enter();
void thread_runtime_leave();
void ensure_thread_cycle_collector();
void ensure_thread_value_roots();

void register_message_state(const std::shared_ptr<message_state> &state);
void register_channel_state(const std::shared_ptr<channel_state> &state);
void register_endpoint_pair_state(
    const std::shared_ptr<endpoint_pair_state> &state);
void register_endpoint_state(
    const std::shared_ptr<thread_endpoint_state> &state);

struct value_t *thread_debug_counts(
    const std::vector<struct value_t *> &args);
struct value_t *thread_collect(
    const std::vector<struct value_t *> &args);

#endif
