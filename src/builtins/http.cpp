#include "http.h"
#include "http_url.h"
#include "http_header.h"
#include "http_cookie.h"
#include "http_async.h"
#include "http_body.h"
#include "http_response.h"
#include "http_enum.h"
#include "http_message.h"
#include "http1_message.h"
#include "http1_client_util.h"
#include "http1_pool.h"
#include "http1_client_sync.h"
#include "http1_client_async.h"
#include "http1_server_io.h"
#include "http1_server_host.h"
#include "http_server_internal.h"
#include "tls_server_options.h"
#include "io_options.h"

#include "net_internal.h"
#include "text_internal.h"
#include "runtime_context.h"
#include "ast.h"
#include "builtin_enum.h"
#include "compression.h"
#include "cookie.h"
#include "encoding.h"
#include "eval.h"
#include "fiber.h"
#include "gc_roots.h"
#include "event_loop.h"
#include "http1_parser.h"
#include "builtins_io.h"
#include "json.h"
#include "net.h"
#include "os_info_builtin.h"
#include "package.h"
#include "parser_lock.h"
#include "path.h"
#include "path_option.h"
#include "platform.h"
#include "process_spawn.h"
#include "repl.h"
#include "runtime_state.h"
#include "symbol.h"
#include "task.h"
#include "thread_channel.h"
#include "worker_pool.h"
#ifdef SKI_ENABLE_HTTP2
#include "http2.h"
#endif
#ifdef SKI_ENABLE_TLS
#include "tls.h"
#endif
#include "valuetype.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <chrono>
#include <cstring>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using ski::http_internal::await_task_value;
using ski::http_internal::drain_http1_pull_body;
using ski::http_internal::http1_pull_body;
using ski::http_internal::read_request_headers_async;
using ski::http_internal::read_message;
using ski::http_internal::read_message_async;
using ski::http_internal::pool_acquire;
using ski::http_internal::pool_add;
using ski::http_internal::pool_discard;
using ski::http_internal::pool_release;
using ski::http_internal::pool_shutdown;
using ski::http_internal::pooled_connection;
using ski::http_internal::async_write;
using ski::http_internal::await_task_timeout;
using ski::http_internal::await_task_value_timeout;
using ski::http_internal::hex_size;
using ski::http_internal::is_redirect_status;
using ski::http_internal::redirect_headers;
using ski::http_internal::write_chunked_body;
using ski::http_internal::write_stream_data;
using ski::http_internal::apply_response_decompression;
using ski::http_internal::do_request;
using ski::http_internal::do_request_once;
using ski::http_internal::http_get_async;
using ski::http_internal::http_post_async;
using ski::http_internal::http_accept;
using ski::http_internal::http_accept_async;
using ski::http_internal::http_listen;
using ski::http_internal::http_listen_tls;
using ski::http_internal::http_respond;
using ski::http_internal::http_respond_async;
using ski::http_internal::http_close_tracked_connections;
using ski::http_internal::http_force_stopping;
using ski::http_internal::http_connection_fn;
using ski::http_internal::http_protocol_config;
using ski::http_internal::make_http_protocol_config;
using ski::http_internal::read_protocol_option;
using ski::http_internal::start_http_server;
using ski::http_internal::parse_tls_certs;
using ski::http_internal::tls_certs_value;
using ski::http_internal::build_server_tls_options;
using ski::http_internal::http_request_async;
using ski::http_internal::http_get;
using ski::http_internal::http_post;
using ski::http_internal::http_request;
using ski::http_internal::build_request;
using ski::http_internal::copy_headers;
using ski::http_internal::redirect_options;
using ski::http_internal::body_value;
using ski::http_internal::fill_request_context;
using ski::http_internal::make_request;
using ski::http_internal::build_response;
using ski::http_internal::make_response;
using ski::http_internal::reason_phrase;
using ski::http_internal::http_close;
using ski::http_internal::http_protocol_name_from_enum;
using ski::http_internal::http_same_site_name_from_enum;
using ski::http_internal::http_set_cookie;
using ski::http_internal::http_upgrade;
using ski::http_internal::http_json_error;
using ski::http_internal::http_json_response;
using ski::http_internal::json_error_response;
using ski::http_internal::json_response_value;
using ski::http_internal::cookies_from_header_values;
using ski::http_internal::http_cookies;
using ski::http_internal::set_cookie_list;
using ski::http_internal::add_header_value;
using ski::http_internal::add_trace_context;
using ski::http_internal::append_headers;
using ski::http_internal::compute_request_id;
using ski::http_internal::first_header_value;
using ski::http_internal::header_exists;
using ski::http_internal::header_value;
using ski::http_internal::headers_dict;
using ski::http_internal::headers_request_close;
using ski::http_internal::make_header_values_dict;
using ski::http_internal::trim_header_text;

using tls_sni_cert = ski_tls_server_options::sni_cert;

namespace {

std::string http_platform_name();
bool request_unsupported_feature(value_t *request,
                                 std::string &message, bool allow_sse,
                                 bool allow_websocket = false);

constexpr long long kHttpShutdownForceGraceMs = 5000;

#if defined(_WIN32)
constexpr int kForceKillSignal = 9;
#else
constexpr int kForceKillSignal = SIGKILL;
#endif

using ski::builtins_internal::free_args;

using ski::http_internal::connection_key;
using ski::http_internal::parse_url;
using ski::http_internal::resolve_redirect_url;
using ski::http_internal::same_http_origin;
using ski::http_internal::split_request_target;
using ski::http_internal::url_parts;

value_t *call_net(int functype, std::vector<value_t *> args) {
    value_t *result = call_net_builtin(functype, args);
    free_args(args);
    return result;
}

value_t *call_io(int functype, std::vector<value_t *> args) {
    value_t *result = call_io_builtin(functype, args);
    free_args(args);
    return result;
}

#ifdef SKI_ENABLE_TLS
value_t *call_tls(int functype, std::vector<value_t *> args) {
    value_t *result = call_tls_builtin(functype, args);
    free_args(args);
    return result;
}
#endif

using ski::builtins_internal::close_socket;

value_t *dict_get(value_t *dict, const char *key) {
    if (!dict || dict->type != T_dict)
        return NULL;
    dict_value_t *value = (dict_value_t *)dict;
    for (size_t i = 0; i < value->payload->items.size(); ++i) {
        value_t *item_key = value->payload->items[i].first;
        if (item_key->type != T_string)
            continue;
        if (std::strcmp(((string_value_t *)item_key)->value, key) == 0)
            return value->payload->items[i].second;
    }
    return NULL;
}

void dict_set(value_t *dict, const std::string &key, value_t *value) {
    if (!dict || dict->type != T_dict) {
        freeval(value);
        return;
    }
    dict_value_t *object = (dict_value_t *)dict;
    for (size_t i = 0; i < object->payload->items.size(); ++i) {
        value_t *item_key = object->payload->items[i].first;
        if (item_key->type == T_string &&
            key == ((string_value_t *)item_key)->value) {
            freeval(object->payload->items[i].second);
            object->payload->items[i].second = value;
            return;
        }
    }
    object->payload->items.push_back(
        std::make_pair(newstrval(key.c_str()), value));
}

bool positive_size_option(value_t *options, const char *key,
                          std::size_t &out) {
    value_t *value = dict_get(options, key);
    if (!value)
        return true;
    if (value->type != T_int ||
        ((int_value_t *)value)->value <= 0) {
        yyerror("std.http: %s must be a positive integer", key);
        return false;
    }
    out = (std::size_t)((int_value_t *)value)->value;
    return true;
}

bool callable_value(value_t *value) {
    return value && (value->type == T_func || value->type == T_builtin ||
                     value->type == T_method);
}

using ski::builtins_internal::lower_ascii;

value_t *http_serve(const std::vector<value_t *> &args,
                    std::shared_ptr<http_server_state> *out_state = nullptr,
                    task_ptr *out_task = nullptr) {
    if (args.size() < 2 || args.size() > 5 || args[0]->type != T_dict ||
        (args[1]->type != T_func && args[1]->type != T_builtin &&
         args[1]->type != T_method && args[1]->type != T_native)) {
        yyerror("std.server expects server, handler, optional "
                "max_requests, max_per_connection, idle_timeout_ms");
        return NULL;
    }
    value_t *socket = dict_get(args[0], "socket");
    if (!socket) {
        yyerror("std.server expects a std.http server");
        return NULL;
    }
    long long max_requests = 0;
    long long max_per_connection = 100;
    long long idle_timeout_ms = 0;
    for (size_t i = 2; i < args.size(); ++i) {
        if (args[i]->type != T_int ||
            ((int_value_t *)args[i])->value < 0) {
            yyerror("std.server limits must be non-negative integers");
            return NULL;
        }
        long long value = ((int_value_t *)args[i])->value;
        if (i == 2)
            max_requests = value;
        else if (i == 3)
            max_per_connection = value;
        else
            idle_timeout_ms = value;
    }

    std::string cert_file;
    std::string key_file;
    std::string client_ca_file;
    std::string client_auth;
    if (!ski_path::option_server_tls_paths(args[0], "std.server",
                                             cert_file, key_file,
                                             client_ca_file))
        return NULL;
    value_t *client_auth_value = dict_get(args[0], "client_auth");
    if (!ski_tls_server_options::client_auth_string(client_auth_value,
                                                      client_auth)) {
        yyerror("std.server: invalid client_auth");
        return NULL;
    }

    std::vector<tls_sni_cert> sni_certs;
    if (!parse_tls_certs(args[0], "std.server", sni_certs))
        return NULL;

    value_t *on_request_body = dict_get(args[0], "on_request_body");
    if (on_request_body && on_request_body->type == T_null)
        on_request_body = NULL;
    if (on_request_body && !callable_value(on_request_body)) {
        yyerror("std.server on_request_body must be a function");
        return NULL;
    }
    bool stream_request_body = false;
    value_t *stream_body_value =
        dict_get(args[0], "stream_request_body");
    if (stream_body_value && stream_body_value->type != T_null) {
        if (stream_body_value->type != T_bool) {
            yyerror("std.server stream_request_body must be a bool");
            return NULL;
        }
        stream_request_body =
            ((bool_value_t *)stream_body_value)->value;
    }
    if (stream_request_body && on_request_body) {
        yyerror("std.server cannot combine stream_request_body with "
                "on_request_body");
        return NULL;
    }

    long long max_connections = 0;
    value_t *max_connections_value = dict_get(args[0], "max_connections");
    if (max_connections_value) {
        if (max_connections_value->type != T_int ||
            ((int_value_t *)max_connections_value)->value < 0) {
            yyerror("std.server max_connections must be a "
                    "non-negative integer");
            return NULL;
        }
        max_connections = ((int_value_t *)max_connections_value)->value;
    }
    std::size_t max_header_bytes = 64 * 1024;
    std::size_t max_headers = 100;
    std::size_t max_body_bytes = 16 * 1024 * 1024;
    if (!positive_size_option(args[0], "max_header_bytes",
                              max_header_bytes) ||
        !positive_size_option(args[0], "max_headers", max_headers) ||
        !positive_size_option(args[0], "max_body_bytes", max_body_bytes))
        return NULL;

    long long handler_timeout_ms = 0;
    value_t *handler_timeout_value =
        dict_get(args[0], "handler_timeout_ms");
    if (handler_timeout_value &&
        handler_timeout_value->type != T_null) {
        if (handler_timeout_value->type != T_int ||
            ((int_value_t *)handler_timeout_value)->value < 0) {
            yyerror("std.server handler_timeout_ms must be a "
                    "non-negative integer");
            return NULL;
        }
        handler_timeout_ms =
            ((int_value_t *)handler_timeout_value)->value;
    }

    http_server_state state;
    state.max_requests = max_requests;
    state.max_per_connection = max_per_connection;
    state.idle_timeout_ms = idle_timeout_ms;
    state.handler_timeout_ms = handler_timeout_ms;
    state.max_connections = max_connections;
    state.stream_request_body = stream_request_body;
    state.on_request_body = on_request_body;
    state.max_header_bytes = max_header_bytes;
    state.max_headers = max_headers;
    state.max_body_bytes = max_body_bytes;
    state.shared = std::make_shared<http_shared_state>();
    state.protocol = read_protocol_option(nullptr, args[0], "http1");
    if (state.protocol.empty())
        return NULL;
#ifdef SKI_ENABLE_HTTP2
    state.http2_enabled = state.protocol != "http1";
#else
    if (state.protocol == "http2") {
        yyerror("std.server: HTTP/2 is not available in this build");
        return NULL;
    }
#endif

    value_t *handler = args[1];
    std::shared_ptr<http_server_state> shared_state =
        std::make_shared<http_server_state>(state);
    http_protocol_config protocol =
        make_http_protocol_config(shared_state.get(), !cert_file.empty());
    if (out_state)
        *out_state = shared_state;
    task_ptr server_task = start_http_server(
        socket, handler, shared_state, cert_file, key_file, client_ca_file,
        client_auth, protocol.alpn, sni_certs, protocol.connection);
    if (!server_task)
        return NULL;
    if (out_task) {
        *out_task = server_task;
        return newnull();
    }
    return await_task_value(new_task_value(std::move(server_task)));
}



http_capabilities make_capabilities(const std::string &strategy,
                                    bool tls, bool http2,
                                    bool stream_body) {
    http_capabilities caps;
    caps.strategy = strategy;
    caps.tls = tls;
    caps.http2 = http2;
    caps.stream_request_body = stream_body;
    caps.stream_response = strategy == "reuse_port";
    caps.websocket = strategy == "reuse_port";
    caps.reuse_port =
        strategy == "reuse_port" && SKI_HAS_REUSE_PORT != 0;
    caps.dispatch = true;
    caps.platform = http_platform_name();
    caps.strategies.push_back("dispatch");
#if SKI_HAS_REUSE_PORT
    caps.strategies.push_back("reuse_port");
#endif
    return caps;
}

bool capability_enabled(const http_capabilities &caps,
                        const std::string &name) {
    if (name == "http1") return caps.http1;
    if (name == "http2") return caps.http2;
    if (name == "tls") return caps.tls;
    if (name == "keep_alive") return caps.keep_alive;
    if (name == "stream_request_body") return caps.stream_request_body;
    if (name == "stream_response") return caps.stream_response;
    if (name == "websocket") return caps.websocket;
    if (name == "sse") return caps.sse;
    if (name == "raw_socket") return caps.raw_socket;
    if (name == "reuse_port") return caps.reuse_port;
    if (name == "dispatch") return caps.dispatch;
    return false;
}

value_t *capabilities_value(const http_capabilities &caps) {
    value_t *result = (value_t *)newdictval();
    dict_set(result, "schema", newintval(1));
    dict_set(result, "platform", newstrval(caps.platform.c_str()));
    value_t *strategy_value = builtin_enum_value(
        "std.server", "Strategy",
        caps.strategy == "reuse_port"
            ? "ReusePort"
            : (caps.strategy == "auto" ? "Auto" : "Dispatch"));
    dict_set(result, "strategy",
             strategy_value ? strategy_value : newnull());
    value_t *strategies = (value_t *)newlistval();
    for (const std::string &name : caps.strategies) {
        value_t *item = builtin_enum_value(
            "std.server", "Strategy",
            name == "reuse_port"
                ? "ReusePort"
                : (name == "auto" ? "Auto" : "Dispatch"));
        ((list_value_t *)strategies)
            ->payload->items.push_back(item ? item : newnull());
    }
    dict_set(result, "strategies", strategies);
    dict_set(result, "http1", newboolval(caps.http1));
    dict_set(result, "http2", newboolval(caps.http2));
    dict_set(result, "tls", newboolval(caps.tls));
    dict_set(result, "keep_alive", newboolval(caps.keep_alive));
    dict_set(result, "stream_request_body",
             newboolval(caps.stream_request_body));
    dict_set(result, "stream_response",
             newboolval(caps.stream_response));
    dict_set(result, "websocket", newboolval(caps.websocket));
    dict_set(result, "sse", newboolval(caps.sse));
    dict_set(result, "raw_socket", newboolval(caps.raw_socket));
    dict_set(result, "reuse_port", newboolval(caps.reuse_port));
    dict_set(result, "dispatch", newboolval(caps.dispatch));
    return result;
}

value_t *thread_server_response(int status, const std::string &message) {
    value_t *response = (value_t *)newdictval();
    value_t *headers = (value_t *)newdictval();
    dict_set(headers, "Content-Type",
             newstrval("text/plain; charset=utf-8"));
    dict_set(response, "status", newintval(status));
    dict_set(response, "headers", headers);
    dict_set(response, "body", newbytesval(message));
    return response;
}

std::string http_platform_name() { return os_platform_name(); }

bool request_unsupported_feature(value_t *request,
                                 std::string &message, bool allow_sse,
                                 bool allow_websocket) {
    value_t *headers = dict_get(request, "headers");
    std::string upgrade =
        lower_ascii(header_value(headers, "Upgrade"));
    if (!allow_websocket &&
        upgrade.find("websocket") != std::string::npos) {
        message = "websocket is not supported";
        return true;
    }
    if (allow_sse)
        return false;
    std::string accept =
        lower_ascii(header_value(headers, "Accept"));
    if (accept.find("text/event-stream") != std::string::npos) {
        message = "sse is not supported";
        return true;
    }
    return false;
}


} // namespace

bool http_protocol_name_from_value(value_t *value, std::string &out) {
    return http_protocol_name_from_enum(value, out);
}

value_t *new_header_values_dict() {
    return make_header_values_dict();
}

void header_values_add(value_t *values, const std::string &name,
                       const std::string &value) {
    add_header_value(values, name, value);
}

std::string http_request_id(value_t *header_values) {
    return compute_request_id(header_values);
}

void add_request_context(value_t *request, const std::string &target,
                         value_t *header_values) {
    fill_request_context(request, target, header_values);
}

value_t *http_json_error_response(long long status, const std::string &code,
                                  const std::string &message,
                                  const std::string &request_id) {
    return json_error_response(status, code, message, request_id);
}

/* Unified server model -------------------------------------------------- *
 * The public server API is model-first.  A server is configured with a
 * model (fiber / threads / processes), a strategy (dispatch / reuse_port)
 * and a protocol (auto / http1 / http2).  The protocol is a layer below the
 * model and is selected per connection by make_http_protocol_config().
 */
value_t *http_server_capabilities_value(const http_capabilities &caps) {
    return capabilities_value(caps);
}

value_t *http_server_thread_response(int status, const std::string &message) {
    return thread_server_response(status, message);
}

bool http_server_request_unsupported_feature(value_t *request,
                                             std::string &message,
                                             bool allow_sse,
                                             bool allow_websocket) {
    return request_unsupported_feature(request, message, allow_sse,
                                       allow_websocket);
}

bool http_server_body_value(value_t *value, std::string &out,
                            const char *who) {
    return body_value(value, out, who);
}

value_t *http_server_net_call(int functype, std::vector<value_t *> args) {
    return call_net(functype, std::move(args));
}

value_t *http_server_io_call(int functype, std::vector<value_t *> args) {
    return call_io(functype, std::move(args));
}

bool http_server_parse_tls_certs(
    value_t *dict, const char *who,
    std::vector<ski_tls_server_options::sni_cert> &out) {
    return parse_tls_certs(dict, who, out);
}

task_ptr http_server_start_http_server(
    value_t *socket, value_t *handler,
    std::shared_ptr<http_server_state> state, const std::string &cert_file,
    const std::string &key_file, const std::string &client_ca_file,
    const std::string &client_auth, const std::vector<std::string> &alpn,
    const std::vector<ski_tls_server_options::sni_cert> &sni_certs,
    const http_connection_fn &connection_fn) {
    return start_http_server(socket, handler, std::move(state), cert_file,
                             key_file, client_ca_file, client_auth, alpn,
                             sni_certs, connection_fn);
}

std::string http_server_read_protocol_option(
    value_t *options, value_t *server, const std::string &fallback) {
    return read_protocol_option(options, server, fallback);
}

std::string http_server_platform_name() { return http_platform_name(); }

#if SKI_HAS_REUSE_PORT
std::shared_ptr<reuse_port_server_state> create_reuse_port_server(
    const std::string &host, int port, const std::string &script,
    const std::string &entry, std::size_t workers, bool worker_vm,
    const std::string &cert_file, const std::string &key_file,
    const std::string &client_ca_file, const std::string &client_auth,
    const std::vector<ski_tls_server_options::sni_cert> &sni_certs,
    std::shared_ptr<http_server_state> config, std::string &error);

std::shared_ptr<reuse_port_server_state> http_server_create_reuse_port_server(
    const std::string &host, int port, const std::string &script,
    const std::string &entry, std::size_t workers, bool worker_vm,
    const std::string &cert_file, const std::string &key_file,
    const std::string &client_ca_file, const std::string &client_auth,
    const std::vector<ski_tls_server_options::sni_cert> &sni_certs,
    std::shared_ptr<http_server_state> config, std::string &error) {
    return create_reuse_port_server(host, port, script, entry, workers,
                                    worker_vm, cert_file, key_file,
                                    client_ca_file, client_auth, sni_certs,
                                    std::move(config), error);
}
#endif

value_t *http_server_await_task(value_t *task_value) {
    return await_task_value(task_value);
}

value_t *http_server_serve_fiber(
    const std::vector<value_t *> &args,
    std::shared_ptr<http_server_state> *out_state, task_ptr *out_task) {
    return http_serve(args, out_state, out_task);
}

value_t *http_server_serve_threads(const std::vector<value_t *> &args) {
    return http_serve_threads(args);
}

value_t *http_server_unsupported_handler(const std::string &message) {
    return thread_server_response(501, message);
}

bool http_server_await_timeout(const task_ptr &task, long long timeout_ms) {
    return await_task_timeout(task, timeout_ms);
}

int http_server_force_kill_signal() { return kForceKillSignal; }

long long http_server_shutdown_force_grace_ms() {
    return kHttpShutdownForceGraceMs;
}

void http_server_close_tracked_connections(
    const std::shared_ptr<http_server_state> &state) {
    http_close_tracked_connections(state);
}

bool http_server_positive_size_option(value_t *options, const char *key,
                                      std::size_t &out) {
    return positive_size_option(options, key, out);
}

bool http_server_callable_value(value_t *value) {
    return callable_value(value);
}

value_t *http_server_listen(const std::vector<value_t *> &args) {
    return http_listen(args);
}

value_t *http_server_listen_tls(const std::vector<value_t *> &args) {
    return http_listen_tls(args);
}

http_capabilities http_server_make_capabilities(
    const std::string &strategy, bool tls, bool http2, bool stream_body) {
    return make_capabilities(strategy, tls, http2, stream_body);
}

bool http_server_capability_enabled(const http_capabilities &caps,
                                    const std::string &name) {
    return capability_enabled(caps, name);
}

#if SKI_HAS_REUSE_PORT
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
                ski_call_function(handler, {request});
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

void http_shutdown() {
    pool_shutdown();
}

static value_t *http_parse_protocol(const std::vector<value_t *> &args) {
    if (args.size() != 1) {
        yyerror("std.http.protocol expects 1 argument");
        return nullptr;
    }
    if (!args[0] || args[0]->type != T_string) {
        yyerror("std.http.protocol expects a string");
        return nullptr;
    }
    const std::string text = ((string_value_t *)args[0])->value;
    if (text == "auto")
        return builtin_enum_value("std.http", "Protocol", "Auto");
    if (text == "http1")
        return builtin_enum_value("std.http", "Protocol", "Http1");
    if (text == "http2")
        return builtin_enum_value("std.http", "Protocol", "Http2");
    yyerror("std.http.protocol must be \"auto\", \"http1\" or \"http2\"");
    return nullptr;
}

static value_t *http_protocol_name_value(
    const std::vector<value_t *> &args) {
    if (args.size() != 1) {
        yyerror("std.http.protocol_name expects 1 argument");
        return nullptr;
    }
    std::string name;
    if (!http_protocol_name_from_value(args[0], name)) {
        yyerror("std.http.protocol_name expects std.http.Protocol");
        return nullptr;
    }
    return newstrval(name.c_str());
}

static value_t *http_parse_same_site(
    const std::vector<value_t *> &args) {
    if (args.size() != 1) {
        yyerror("std.http.same_site expects 1 argument");
        return nullptr;
    }
    if (!args[0] || args[0]->type != T_string) {
        yyerror("std.http.same_site expects a string");
        return nullptr;
    }
    const std::string text = ((string_value_t *)args[0])->value;
    if (text == "lax" || text == "Lax")
        return builtin_enum_value("std.http", "SameSite", "Lax");
    if (text == "strict" || text == "Strict")
        return builtin_enum_value("std.http", "SameSite", "Strict");
    if (text == "none" || text == "None")
        return builtin_enum_value("std.http", "SameSite", "None");
    yyerror("std.http.same_site must be \"lax\", \"strict\" or \"none\"");
    return nullptr;
}

static value_t *http_same_site_name_value(
    const std::vector<value_t *> &args) {
    if (args.size() != 1) {
        yyerror("std.http.same_site_name expects 1 argument");
        return nullptr;
    }
    std::string name;
    if (!http_same_site_name_from_enum(args[0], name)) {
        yyerror("std.http.same_site_name expects std.http.SameSite");
        return nullptr;
    }
    return newstrval(name.c_str());
}

struct value_t *call_http_builtin(
    int functype, const std::vector<struct value_t *> &args) {
    switch (functype) {
        case B_http_request:
            return http_request(args);
        case B_http_get:
            return http_get(args);
        case B_http_post:
            return http_post(args);
        case B_http_request_async:
            return http_request_async(args);
        case B_http_get_async:
            return http_get_async(args);
        case B_http_post_async:
            return http_post_async(args);
        case B_http_listen:
            return http_listen(args);
        case B_http_listen_tls:
            return http_listen_tls(args);
        case B_http_accept:
            return http_accept(args);
        case B_http_accept_async:
            return http_accept_async(args);
        case B_http_respond:
            return http_respond(args);
        case B_http_respond_async:
            return http_respond_async(args);
        case B_http_upgrade:
            return http_upgrade(args);
        case B_http_cookies:
            return http_cookies(args);
        case B_http_read_body:
            return http_read_body(args);
        case B_http_close:
            return http_close(args);
        case B_http_json_response:
            return http_json_response(args);
        case B_http_json_error:
            return http_json_error(args);
        case B_http_set_cookie:
            return http_set_cookie(args);
        case B_http_server:
            return http_server_create(args);
        case B_http_protocol:
            return http_parse_protocol(args);
        case B_http_protocol_name:
            return http_protocol_name_value(args);
        case B_http_same_site:
            return http_parse_same_site(args);
        case B_http_same_site_name:
            return http_same_site_name_value(args);
        default:
            yyerror("unknown http function");
            return NULL;
    }
}
