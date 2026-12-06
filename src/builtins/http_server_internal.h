#ifndef SKEIN_HTTP_SERVER_INTERNAL_H
#define SKEIN_HTTP_SERVER_INTERNAL_H

#include "http.h"
#include "task.h"
#include "valuetype.h"

#include "tls_server_options.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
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

struct thread_pool_link;

#if SKEIN_HAS_REUSE_PORT

struct reuse_port_server_state
    : std::enable_shared_from_this<reuse_port_server_state> {
    std::shared_ptr<http_shared_state> shared;
    std::shared_ptr<http_server_state> config;
    std::string host;
    int port = 0;
    std::string cert_file;
    std::string key_file;
    std::string client_ca_file;
    std::string client_auth;
    std::vector<skein_tls_server_options::sni_cert> certs;
    std::string script;
    std::string entry = "handle";
    bool worker_vm = false;
    bool http2_enabled = false;
    bool unsupported_501 = false;
    std::string unsupported_message;
    std::size_t worker_count = 0;
    std::vector<std::thread> threads;
    std::mutex mutex;
    std::condition_variable cv;
    std::size_t ready = 0;
    bool startup_failed = false;
    std::string startup_error;
    bool joined = false;
    std::atomic<long long> alive{0};
    std::atomic<long long> active{0};
    std::atomic<long long> completed{0};
    std::atomic<long long> failed{0};

    ~reuse_port_server_state() {
        stop_server();
        join_server();
    }

    void stop_server() {
        if (shared)
            shared->stopping.store(true);
    }

    bool wait_server(long long timeout_ms) {
        if (timeout_ms <= 0) {
            while (alive.load() > 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return true;
        }
        const auto deadline = std::chrono::steady_clock::now() +
            std::chrono::milliseconds(timeout_ms);
        while (alive.load() > 0) {
            if (std::chrono::steady_clock::now() >= deadline)
                return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    void join_server() {
        bool should_join = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (!joined) {
                joined = true;
                should_join = true;
            }
        }
        if (!should_join)
            return;
        for (std::thread &thread : threads) {
            if (thread.joinable())
                thread.join();
        }
    }

    long long alive_workers() const { return alive.load(); }
    long long active_requests() const { return active.load(); }
    long long completed_requests() const { return completed.load(); }
    long long failed_requests() const { return failed.load(); }
    std::size_t workers() const { return worker_count; }
    std::shared_ptr<http_shared_state> shared_state() const {
        return shared;
    }
    std::size_t max_requests() const {
        return config ? (std::size_t)config->max_requests : 0;
    }
};

void reuse_port_worker_fail(
    const std::shared_ptr<reuse_port_server_state> &server,
    const std::string &error) {
    {
        std::lock_guard<std::mutex> lock(server->mutex);
        if (!server->startup_failed) {
            server->startup_failed = true;
            server->startup_error = error;
        }
    }
    server->cv.notify_all();
}

value_t *make_reuse_handler(
    const std::shared_ptr<reuse_port_server_state> &server,
    value_t *handler, std::size_t worker_index) {
    return newnativeval(
        [server, handler, worker_index](
            const std::vector<value_t *> &args) -> value_t * {
            if (args.empty() || !args[0] || args[0]->type != T_dict)
                return nullptr;
            if (server->unsupported_501)
                return thread_server_response(
                    501, server->unsupported_message);
            server->active.fetch_add(1);
            value_t *source = args[0];
            std::string unsupported;
            if (request_unsupported_feature(source, unsupported, true,
                                            true)) {
                server->active.fetch_sub(1);
                return thread_server_response(501, unsupported);
            }
            value_t *request = (value_t *)newdictval();
            const char *fields[] = {
                "method", "path", "target", "query", "cookies",
                "header_values", "request_id", "client_ip",
                "forwarded_for", "forwarded_proto", "trace_id", "span_id",
                "parent_span_id", "trace_flags", "traceparent", "headers",
                "body", "http_major", "http_minor", "keep_alive",
                "body_reader", "socket", "connection_id", "scheme",
                "authority"};
            for (const char *field : fields) {
                value_t *value = dict_get(source, field);
                if (value)
                    dict_set(request, field, dupval(value));
            }
            value_t *socket = dict_get(source, "socket");
            if (socket) {
                value_t *peer =
                    call_net(B_net_tcp_peer_addr, {dupval(socket)});
                if (peer && peer->type == T_dict) {
                    value_t *address = dict_get(peer, "address");
                    value_t *port = dict_get(peer, "port");
                    if (address)
                        dict_set(request, "remote_addr",
                                 dupval(address));
                    if (port)
                        dict_set(request, "remote_port",
                                 dupval(port));
                }
                freeval(peer);
            }
            dict_set(request, "worker_id",
                     newintval((long long)worker_index));

            value_t *response =
                skein_call_function(handler, {request});
            if (response && is_task_value(response))
                response = await_task_value(response);
            if (response)
                server->completed.fetch_add(1);
            else
                server->failed.fetch_add(1);
            server->active.fetch_sub(1);
            return response;
        },
        server);
}

void reuse_port_worker_main(
    std::shared_ptr<reuse_port_server_state> server,
    std::size_t worker_index,
    std::shared_ptr<const thread_env_snapshot> env_snapshot) {
    thread_env_install(env_snapshot);
    server->alive.fetch_add(1);
    std::string error;
    thread_worker_begin(server->worker_vm, error);

    struct value_t *handler = nullptr;
    bool loaded = false;
    try {
        package_configure(server->script, {});
        if (parse_worker_source(server->script, error)) {
            handler = lookup_global_symbol(server->entry.c_str());
            if (!callable_value(handler))
                error = "worker entry function not found: " +
                        server->entry;
            else
                loaded = true;
        }
    } catch (const std::exception &e) {
        error = e.what();
    } catch (...) {
        error = "worker startup failed";
    }

    if (!loaded) {
        reuse_port_worker_fail(server, error);
        thread_worker_end();
        server->alive.fetch_sub(1);
        return;
    }

    std::vector<value_t *> listen_args;
    listen_args.push_back(newstrval(server->host.c_str()));
    listen_args.push_back(newintval(server->port));
    listen_args.push_back(newintval(0));
    listen_args.push_back(newstrval("any"));
    value_t *options = (value_t *)newdictval();
    dict_set(options, "reuse_port", newboolval(true));
    listen_args.push_back(options);
    value_t *listener = call_net(B_net_tcp_listen, listen_args);
    if (!listener) {
        reuse_port_worker_fail(
            server, "could not bind reuse_port listener");
        thread_worker_end();
        server->alive.fetch_sub(1);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(server->mutex);
        ++server->ready;
    }
    server->cv.notify_all();

    std::shared_ptr<http_server_state> state =
        std::make_shared<http_server_state>(*server->config);
    state->shared = server->shared;
    state->tracked_connections =
        std::make_shared<http_connection_registry>();
    value_t *wrapped = make_reuse_handler(server, handler, worker_index);

    http_protocol_config protocol =
        make_http_protocol_config(state.get(), !server->cert_file.empty());

    task_ptr task = start_http_server(
        listener, wrapped, state, server->cert_file, server->key_file,
        server->client_ca_file, server->client_auth, protocol.alpn,
        server->certs, protocol.connection);
    if (task) {
        value_t *result = fiber_await_task(task);
        freeval(result);
    }
    freeval(wrapped);
    freeval(listener);
    thread_worker_end();
    server->alive.fetch_sub(1);
}

std::shared_ptr<reuse_port_server_state> create_reuse_port_server(
    const std::string &host, int port, const std::string &script,
    const std::string &entry, std::size_t workers, bool worker_vm,
    const std::string &cert_file, const std::string &key_file,
    const std::string &client_ca_file, const std::string &client_auth,
    const std::vector<tls_sni_cert> &sni_certs,
    std::shared_ptr<http_server_state> config, std::string &error) {
    std::shared_ptr<reuse_port_server_state> server =
        std::make_shared<reuse_port_server_state>();
    server->shared = config->shared;
    server->config = std::move(config);
    server->http2_enabled = server->config->http2_enabled;
    server->unsupported_501 = server->config->unsupported_501;
    server->unsupported_message = server->config->unsupported_message;
    server->host = host;
    server->port = port;
    server->script = script;
    server->entry = entry;
    server->worker_vm = worker_vm;
    server->worker_count = workers;
    server->cert_file = cert_file;
    server->key_file = key_file;
    server->client_ca_file = client_ca_file;
    server->client_auth = client_auth;
    server->certs = sni_certs;

    try {
        for (std::size_t i = 0; i < workers; ++i)
            server->threads.emplace_back(reuse_port_worker_main, server, i,
                                         thread_env_capture());
    } catch (const std::exception &) {
        error = "could not start reuse_port workers";
        server->stop_server();
        server->join_server();
        return nullptr;
    }

    std::unique_lock<std::mutex> lock(server->mutex);
    {
        parser_lock_suspend parse_suspend;
        server->cv.wait(lock, [&server, workers] {
            return server->startup_failed || server->ready >= workers;
        });
    }
    if (server->startup_failed) {
        error = server->startup_error;
        lock.unlock();
        server->stop_server();
        server->join_server();
        return nullptr;
    }
    return server;
}

#endif

struct thread_server_state : std::enable_shared_from_this<thread_server_state> {
    std::shared_ptr<thread_pool_link> pool;
    std::shared_ptr<http_server_state> http;
    task_ptr server_task;
    std::string script;
    std::string strategy = "pool";
    long long worker_timeout_ms = 30000;
    bool joined = false;
    bool tls = false;
    bool unsupported_501 = false;
    std::string unsupported_message;
    std::mutex mutex;
    value_t *on_request_body = nullptr;
#if SKEIN_HAS_REUSE_PORT
    std::shared_ptr<reuse_port_server_state> reuse;
#endif

    ~thread_server_state() {
        freeval(on_request_body);
        on_request_body = nullptr;
#if SKEIN_HAS_REUSE_PORT
        if (reuse) {
            reuse->stop_server();
            reuse->join_server();
        }
#endif
    }
};

struct process_server_state
    : std::enable_shared_from_this<process_server_state> {
    std::string strategy;
    bool tls = false;
    bool unsupported_501 = false;
    std::string unsupported_message;
    std::shared_ptr<http_shared_state> shared;
    long long workers = 0;
    long long max_requests = 0;
    std::string script;
    std::string entry = "handle";

    value_t *pool = nullptr;
    task_ptr server_task;
    std::shared_ptr<http_server_state> http;
    bool pool_shutdown = false;

    std::vector<value_t *> children;
    bool joined = false;
    std::mutex mutex;

    ~process_server_state();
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
bool http_server_await_timeout(const task_ptr &task, long long timeout_ms);
int http_server_force_kill_signal();
long long http_server_shutdown_force_grace_ms();
long long http_server_drain_effective_timeout(long long timeout_ms);
void http_server_close_tracked_connections(
    const std::shared_ptr<http_server_state> &state);
void process_server_close_pool(process_server_state *server);
value_t *new_process_server_value(
    const std::shared_ptr<process_server_state> &server);
value_t *new_thread_server_value(
    const std::shared_ptr<thread_server_state> &server);
std::shared_ptr<http_shared_state> http_server_map_shared_state_file(
    const std::string &path, bool create, std::string &error);
std::string http_server_escape_skein_string(const std::string &text);
std::string http_server_make_worker_bootstrap(const std::string &script,
                                              const std::string &entry);
bool http_server_write_worker_bootstrap(const std::string &source,
                                        std::string &path,
                                        std::string &error);

#endif
