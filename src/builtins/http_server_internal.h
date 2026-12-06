#ifndef SKEIN_HTTP_SERVER_INTERNAL_H
#define SKEIN_HTTP_SERVER_INTERNAL_H

#include "http.h"
#include "task.h"
#include "valuetype.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

/* Server runtime state shared by the HTTP protocol implementation and the
 * standalone server entry point in http_server.cpp. */
struct http_connection_registry {
    std::mutex mutex;
    std::vector<value_t *> streams;
};

struct http_server_state {
    long long max_requests = 0;
    long long max_per_connection = 100;
    long long idle_timeout_ms = 0;
    long long handler_timeout_ms = 0;
    long long max_connections = 0;
    bool stream_request_body = false;
    value_t *on_request_body = NULL;
    std::size_t max_header_bytes = 64 * 1024;
    std::size_t max_headers = 100;
    std::size_t max_body_bytes = 16 * 1024 * 1024;
    bool http2_enabled = false;
    std::string protocol = "http1";
    long long h2_max_concurrent_streams = 16;
    bool unsupported_501 = false;
    std::string unsupported_message;
    std::shared_ptr<http_shared_state> shared;
    std::shared_ptr<std::atomic<bool>> force_stop =
        std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<http_connection_registry> tracked_connections =
        std::make_shared<http_connection_registry>();
};

struct http_capabilities {
    bool http1 = true;
    bool http2 = false;
    bool tls = false;
    bool keep_alive = true;
    bool stream_request_body = false;
    bool stream_response = false;
    bool websocket = false;
    bool sse = false;
    bool raw_socket = false;
    bool reuse_port = false;
    bool dispatch = true;
    std::string strategy;
    std::vector<std::string> strategies;
    std::string platform;
};

struct unified_server_state
    : std::enable_shared_from_this<unified_server_state> {
    std::string model;
    std::string strategy;
    std::string protocol;
    bool tls = false;
    bool started = false;
    bool joined = false;
    bool stream_request_body = false;
    bool unsupported_501 = false;
    long long served = 0;
    std::string unsupported_message;
    value_t *config = nullptr;
    value_t *listener = nullptr;
    value_t *handler = nullptr;
    value_t *inner = nullptr;
    std::vector<value_t *> start_args;
    task_ptr fiber_task;
    std::shared_ptr<http_server_state> fiber_state;
    std::mutex mutex;

    ~unified_server_state() {
        for (value_t *value : start_args)
            freeval(value);
        if (config)
            freeval(config);
        if (listener)
            freeval(listener);
        if (handler)
            freeval(handler);
        if (inner)
            freeval(inner);
    }
};

/* http_server.cpp entry point and the small set of stable adapters it needs
 * from the protocol implementation. */
value_t *http_server_create(const std::vector<value_t *> &args);

bool http_server_positive_size_option(value_t *options, const char *key,
                                      std::size_t &out);
bool http_server_callable_value(value_t *value);
value_t *http_server_listen(const std::vector<value_t *> &args);
value_t *http_server_listen_tls(const std::vector<value_t *> &args);
http_capabilities http_server_make_capabilities(
    const std::string &strategy, bool tls, bool http2, bool stream_body);
bool http_server_capability_enabled(const http_capabilities &caps,
                                    const std::string &name);
value_t *http_server_wrap_state(
    const std::shared_ptr<unified_server_state> &state);

value_t *http_server_capabilities_value(const http_capabilities &caps);
value_t *http_server_await_task(value_t *task_value);
value_t *http_server_serve_fiber(
    const std::vector<value_t *> &args,
    std::shared_ptr<http_server_state> *out_state, task_ptr *out_task);
value_t *http_server_serve_threads(const std::vector<value_t *> &args);
value_t *http_server_serve_processes(const std::vector<value_t *> &args);
value_t *http_server_unsupported_handler(const std::string &message);

#endif
