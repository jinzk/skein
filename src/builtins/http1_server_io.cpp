#include "http1_server_io.h"

#include "builtin_ids.h"
#include "builtins_io.h"
#include "fiber.h"
#include "http.h"
#include "http1_client_util.h"
#include "http1_message.h"
#include "http1_pool.h"
#include "http_async.h"
#include "http_header.h"
#include "http_message.h"
#include "io_options.h"
#include "net.h"
#include "net_internal.h"
#include "symbol.h"
#include "task.h"
#include "text_internal.h"
#include "tls_server_options.h"
#include "valuetype.h"
#ifdef SKI_ENABLE_TLS
#include "tls.h"
#endif

#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ski {
namespace http_internal {

namespace {

using ski::builtins_internal::close_socket;
using ski::builtins_internal::free_args;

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

value_t *dict_get(value_t *dict, const char *key) {
    if (!dict || dict->type != T_dict)
        return NULL;
    dict_value_t *object = (dict_value_t *)dict;
    for (size_t i = 0; i < object->payload->items.size(); ++i) {
        value_t *item_key = object->payload->items[i].first;
        if (item_key->type == T_string &&
            std::strcmp(((string_value_t *)item_key)->value, key) == 0)
            return object->payload->items[i].second;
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

} // namespace

value_t *http_listen(const std::vector<value_t *> &args) {
    if (args.size() < 2 || args.size() > 3 || args[0]->type != T_string ||
        args[1]->type != T_int) {
        yyerror("std.http.listen expects host, port, and optional timeout");
        return NULL;
    }
    long long port = ((int_value_t *)args[1])->value;
    if (port < 0 || port > 65535) {
        yyerror("std.http.listen port must be between 0 and 65535");
        return NULL;
    }
    long long timeout_ms = 0;
    if (args.size() == 3) {
        if (args[2]->type != T_int ||
            ((int_value_t *)args[2])->value < 0) {
            yyerror("std.http.listen timeout must be a non-negative integer");
            return NULL;
        }
        timeout_ms = ((int_value_t *)args[2])->value;
    }

    std::vector<value_t *> listen_args;
    listen_args.push_back(dupval(args[0]));
    listen_args.push_back(newintval(port));
    listen_args.push_back(newintval(timeout_ms));
    value_t *listener = call_net(B_net_tcp_listen, listen_args);
    if (!listener)
        return NULL;

    std::vector<value_t *> addr_args;
    addr_args.push_back(dupval(listener));
    value_t *addr = call_net(B_net_local_addr, addr_args);
    if (!addr) {
        close_socket(listener);
        freeval(listener);
        return NULL;
    }

    value_t *server = (value_t *)newdictval();
    dict_set(server, "socket", listener);
    dict_set(server, "host", dupval(args[0]));
    value_t *actual_port = dict_get(addr, "port");
    if (actual_port)
        dict_set(server, "port", dupval(actual_port));
    else
        dict_set(server, "port", newintval(port));
    freeval(addr);
    return server;
}

using tls_sni_cert = ski_tls_server_options::sni_cert;

bool parse_tls_certs(value_t *dict, const char *who,
                     std::vector<tls_sni_cert> &out) {
    std::string parse_error;
    ski_tls_server_options::options parsed;
    if (!ski_tls_server_options::parse(dict, who, parsed, parse_error)) {
        if (!parse_error.empty())
            yyerror("%s", parse_error.c_str());
        return false;
    }
    out = std::move(parsed.certs);
    return true;
}

#ifdef SKI_ENABLE_TLS

value_t *build_server_tls_options(value_t *server) {
    value_t *client_ca = dict_get(server, "client_ca_path");
    value_t *client_auth = dict_get(server, "client_auth");
    value_t *alpn = dict_get(server, "alpn");
    value_t *certs = dict_get(server, "certs");
    if (!client_ca && !client_auth && !alpn && !certs)
        return NULL;
    value_t *options = (value_t *)newdictval();
    if (client_ca)
        dict_set(options, "client_ca_path", dupval(client_ca));
    if (client_auth)
        dict_set(options, "client_auth", dupval(client_auth));
    if (alpn)
        dict_set(options, "alpn", dupval(alpn));
    if (certs)
        dict_set(options, "certs", dupval(certs));
    return options;
}

value_t *tls_certs_value(const std::vector<tls_sni_cert> &certs) {
    value_t *list = (value_t *)newlistval();
    for (const tls_sni_cert &cert : certs) {
        value_t *item = (value_t *)newdictval();
        dict_set(item, "server_name", newstrval(cert.server_name.c_str()));
        dict_set(item, "cert_path", newstrval(cert.cert_file.c_str()));
        dict_set(item, "key_path", newstrval(cert.key_file.c_str()));
        ((list_value_t *)list)->payload->items.push_back(item);
    }
    return list;
}
#endif

value_t *http_listen_tls(const std::vector<value_t *> &args) {
    if (args.size() < 4 || args.size() > 6 || args[0]->type != T_string ||
        args[1]->type != T_int || args[2]->type != T_string ||
        args[3]->type != T_string) {
        yyerror("std.http.listen_tls expects host, port, cert file, key file, "
                "optional timeout, and optional options");
        return NULL;
    }
#ifndef SKI_ENABLE_TLS
    yyerror("std.http.listen_tls: TLS is disabled");
    return NULL;
#else
    long long timeout_ms = 0;
    value_t *tls_options = NULL;
    std::string cert_path;
    std::string key_path;
    if (!ski_path::value_file(((string_value_t *)args[2])->value,
                                "std.http.listen_tls", cert_path) ||
        !ski_path::value_file(((string_value_t *)args[3])->value,
                                "std.http.listen_tls", key_path))
        return NULL;
    if (args.size() >= 5) {
        if (args[4]->type == T_int) {
            if (((int_value_t *)args[4])->value < 0) {
                yyerror("std.http.listen_tls timeout must be a non-negative "
                        "integer");
                return NULL;
            }
            timeout_ms = ((int_value_t *)args[4])->value;
            if (args.size() == 6) {
                if (args[5]->type != T_dict) {
                    yyerror("std.http.listen_tls options must be a dict");
                    return NULL;
                }
                tls_options = args[5];
            }
        } else if (args[4]->type == T_dict) {
            if (args.size() == 6) {
                yyerror("std.http.listen_tls options must be the last "
                        "argument");
                return NULL;
            }
            tls_options = args[4];
        } else {
            yyerror("std.http.listen_tls expects an optional timeout or "
                    "options dict");
            return NULL;
        }
    }
    if (tls_options) {
        std::string ignored;
        if (!ski_path::option_file(tls_options, "client_ca_path",
                                     "std.http.listen_tls", ignored))
            return NULL;
        value_t *client_auth = dict_get(tls_options, "client_auth");
        value_t *alpn = dict_get(tls_options, "alpn");
        std::string ignored_auth;
        if (!ski_tls_server_options::client_auth_string(
                client_auth, ignored_auth)) {
            yyerror("std.http.listen_tls client_auth must be "
                    "std.tls.ClientAuth");
            return NULL;
        }
        if (alpn && alpn->type != T_list) {
            yyerror("std.http.listen_tls alpn must be a list");
            return NULL;
        }
        std::vector<tls_sni_cert> certs;
        if (!parse_tls_certs(tls_options, "std.http.listen_tls", certs))
            return NULL;
    }

    std::vector<value_t *> listen_args;
    listen_args.push_back(dupval(args[0]));
    listen_args.push_back(dupval(args[1]));
    listen_args.push_back(newintval(timeout_ms));
    value_t *server = http_listen(listen_args);
    free_args(listen_args);
    if (!server)
        return NULL;
    dict_set(server, "cert_path", newstrval(cert_path.c_str()));
    dict_set(server, "key_path", newstrval(key_path.c_str()));
    if (tls_options) {
        value_t *client_ca = dict_get(tls_options, "client_ca_path");
        value_t *client_auth = dict_get(tls_options, "client_auth");
        value_t *alpn = dict_get(tls_options, "alpn");
        value_t *certs = dict_get(tls_options, "certs");
        if (client_ca)
            dict_set(server, "client_ca_path", dupval(client_ca));
        if (client_auth)
            dict_set(server, "client_auth", dupval(client_auth));
        if (alpn)
            dict_set(server, "alpn", dupval(alpn));
        if (certs)
            dict_set(server, "certs", dupval(certs));
    }
    return server;
#endif
}

value_t *http_accept(const std::vector<value_t *> &args) {
    if (args.size() < 1 || args.size() > 2 || args[0]->type != T_dict) {
        yyerror("std.http.accept expects a server handle and optional timeout");
        return NULL;
    }
    value_t *socket = dict_get(args[0], "socket");
    if (!socket) {
        yyerror("std.http.accept expects a std.http server");
        return NULL;
    }
    long long timeout_ms = 0;
    if (args.size() == 2) {
        if (args[1]->type != T_int ||
            ((int_value_t *)args[1])->value < 0) {
            yyerror("std.http.accept timeout must be a non-negative integer");
            return NULL;
        }
        timeout_ms = ((int_value_t *)args[1])->value;
    }
    std::size_t max_header_bytes = 64 * 1024;
    std::size_t max_headers = 100;
    std::size_t max_body_bytes = 16 * 1024 * 1024;
    if (!positive_size_option(args[0], "max_header_bytes",
                              max_header_bytes) ||
        !positive_size_option(args[0], "max_headers", max_headers) ||
        !positive_size_option(args[0], "max_body_bytes", max_body_bytes))
        return NULL;

    std::vector<value_t *> accept_args;
    accept_args.push_back(dupval(socket));
    accept_args.push_back(newintval(timeout_ms));
    value_t *client = call_net(B_net_tcp_accept, accept_args);
    if (!client)
        return NULL;

    value_t *stream = client;
    value_t *cert = dict_get(args[0], "cert_path");
    value_t *key = dict_get(args[0], "key_path");
    if (cert || key) {
        if (!cert || !key || cert->type != T_string ||
            key->type != T_string) {
            yyerror("std.http.accept: invalid TLS server certificate");
            close_socket(client);
            freeval(client);
            return NULL;
        }
#ifdef SKI_ENABLE_TLS
        std::vector<value_t *> tls_args;
        tls_args.push_back(dupval(client));
        tls_args.push_back(dupval(cert));
        tls_args.push_back(dupval(key));
        value_t *tls_options = build_server_tls_options(args[0]);
        if (tls_options)
            tls_args.push_back(tls_options);
        stream = call_tls(B_tls_server, tls_args);
        if (!stream) {
            close_socket(client);
            freeval(client);
            return NULL;
        }
        freeval(client);
#else
        yyerror("std.http.accept: TLS is disabled");
        close_socket(client);
        freeval(client);
        return NULL;
#endif
    }

    http1::message message;
    if (!read_message(stream, true, timeout_ms, message, NULL, NULL, NULL,
                      max_body_bytes, max_header_bytes, max_headers)) {
        close_socket(stream);
        freeval(stream);
        return NULL;
    }

    value_t *request = make_request(stream, message);
    freeval(stream);
    return request;
}

value_t *http_accept_async(const std::vector<value_t *> &args) {
    if (args.size() < 1 || args.size() > 2 || args[0]->type != T_dict) {
        yyerror("std.http.accept_async expects a server handle and optional "
                "timeout");
        return NULL;
    }
    value_t *socket = dict_get(args[0], "socket");
    if (!socket) {
        yyerror("std.http.accept_async expects a std.http server");
        return NULL;
    }
    std::string cert_file;
    std::string key_file;
    value_t *cert_value = dict_get(args[0], "cert_path");
    value_t *key_value = dict_get(args[0], "key_path");
    if (cert_value || key_value) {
        if (!cert_value || !key_value ||
            cert_value->type != T_string || key_value->type != T_string) {
            yyerror("std.http.accept_async: invalid TLS server certificate");
            return NULL;
        }
        cert_file = ((string_value_t *)cert_value)->value;
        key_file = ((string_value_t *)key_value)->value;
    }
#ifdef SKI_ENABLE_TLS
    value_t *tls_options =
        cert_file.empty() ? NULL : build_server_tls_options(args[0]);
#else
    value_t *tls_options = NULL;
#endif
    long long timeout_ms = 0;
    if (args.size() == 2) {
        if (args[1]->type != T_int ||
            ((int_value_t *)args[1])->value < 0) {
            yyerror("std.http.accept_async timeout must be a non-negative "
                    "integer");
            return NULL;
        }
        timeout_ms = ((int_value_t *)args[1])->value;
    }
    std::size_t max_header_bytes = 64 * 1024;
    std::size_t max_headers = 100;
    std::size_t max_body_bytes = 16 * 1024 * 1024;
    if (!positive_size_option(args[0], "max_header_bytes",
                              max_header_bytes) ||
        !positive_size_option(args[0], "max_headers", max_headers) ||
        !positive_size_option(args[0], "max_body_bytes", max_body_bytes))
        return NULL;

    value_t *listener = dupval(socket);
    task_ptr task = fiber_start_async([listener, timeout_ms, cert_file,
                                       key_file, tls_options, max_header_bytes,
                                       max_headers, max_body_bytes]() {
        std::vector<value_t *> accept_args;
        accept_args.push_back(dupval(listener));
        accept_args.push_back(newintval(timeout_ms));
        value_t *client = await_task_value(
            call_net(B_net_tcp_accept_async, accept_args));
        if (!client) {
            freeval(listener);
            return (value_t *)NULL;
        }

        value_t *stream = client;
        if (!cert_file.empty()) {
#ifdef SKI_ENABLE_TLS
            std::vector<value_t *> tls_args;
            tls_args.push_back(dupval(client));
            tls_args.push_back(newstrval(cert_file.c_str()));
            tls_args.push_back(newstrval(key_file.c_str()));
            if (tls_options)
                tls_args.push_back(tls_options);
            stream = call_tls(B_tls_server, tls_args);
            if (!stream) {
                close_socket(client);
                freeval(client);
                freeval(listener);
                return (value_t *)NULL;
            }
            freeval(client);
#else
            yyerror("std.http.accept_async: TLS is disabled");
            close_socket(client);
            freeval(client);
            freeval(listener);
            return (value_t *)NULL;
#endif
        }

        http1::message message;
        if (!read_message_async(stream, true, timeout_ms, message, NULL,
                                max_body_bytes, NULL, max_header_bytes,
                                max_headers)) {
            close_socket(stream);
            freeval(stream);
            freeval(listener);
            return (value_t *)NULL;
        }

        value_t *request = make_request(stream, message);
        freeval(stream);
        freeval(listener);
        return request;
    });
    if (!task) {
        freeval(listener);
        return NULL;
    }
    return new_task_value(std::move(task));
}

value_t *http_respond(const std::vector<value_t *> &args) {
    if (args.size() < 2 || args.size() > 4 || args[0]->type != T_dict ||
        args[1]->type != T_int) {
        yyerror("std.http.respond expects request, status, optional headers, "
                "optional body");
        return NULL;
    }
    value_t *socket = dict_get(args[0], "socket");
    if (!socket) {
        yyerror("std.http.respond expects an HTTP request handle");
        return NULL;
    }
    long long status = ((int_value_t *)args[1])->value;
    if (status < 100 || status > 999) {
        yyerror("std.http.respond status is invalid");
        return NULL;
    }

    value_t *headers = args.size() >= 3 ? args[2] : NULL;
    if (headers && headers->type != T_dict && headers->type != T_null) {
        yyerror("std.http.respond headers must be a dict or null");
        return NULL;
    }
    std::string body;
    generator_ptr body_generator;
    bool chunked = false;
    if (args.size() == 4) {
        if (fiber_is_generator(args[3])) {
            if (!get_generator_value(args[3], body_generator))
                return NULL;
            chunked = true;
        } else if (!body_value(args[3], body, "std.http.respond")) {
            return NULL;
        }
    }

    std::string error;
    std::string response =
        build_response((int)status, headers, body, false, error, chunked);
    if (response.empty()) {
        yyerror("std.http.respond: %s", error.c_str());
        return NULL;
    }

    std::vector<value_t *> write_args;
    write_args.push_back(dupval(socket));
    write_args.push_back(newbytesval(response));
    write_args.push_back(io_timeout_options(0));
    value_t *written = call_io(B_io_write_all, write_args);
    if (!written) {
        close_socket(socket);
        return NULL;
    }
    freeval(written);
    if (chunked &&
        !write_chunked_body(socket, body_generator, 0, false)) {
        close_socket(socket);
        return NULL;
    }
    close_socket(socket);
    return newboolval(true);
}

value_t *http_respond_async(const std::vector<value_t *> &args) {
    if (args.size() < 2 || args.size() > 4 || args[0]->type != T_dict ||
        args[1]->type != T_int) {
        yyerror("std.http.respond_async expects request, status, optional "
                "headers, optional body");
        return NULL;
    }
    value_t *socket = dict_get(args[0], "socket");
    if (!socket) {
        yyerror("std.http.respond_async expects an HTTP request handle");
        return NULL;
    }
    long long status = ((int_value_t *)args[1])->value;
    if (status < 100 || status > 999) {
        yyerror("std.http.respond_async status is invalid");
        return NULL;
    }

    value_t *headers = args.size() >= 3 ? args[2] : NULL;
    if (headers && headers->type != T_dict && headers->type != T_null) {
        yyerror("std.http.respond_async headers must be a dict or null");
        return NULL;
    }
    std::string body;
    generator_ptr body_generator;
    bool chunked = false;
    if (args.size() == 4) {
        if (fiber_is_generator(args[3])) {
            if (!get_generator_value(args[3], body_generator))
                return NULL;
            chunked = true;
        } else if (!body_value(args[3], body, "std.http.respond_async")) {
            return NULL;
        }
    }

    std::string error;
    std::string response =
        build_response((int)status, headers, body, false, error, chunked);
    if (response.empty()) {
        yyerror("std.http.respond_async: %s", error.c_str());
        return NULL;
    }

    value_t *client = dupval(socket);
    task_ptr task = fiber_start_async(
        [client, response, body_generator, chunked]() {
        bool ok = async_write(client, response, 0);
        if (ok && chunked)
            ok = write_chunked_body(client, body_generator, 0, true);
        close_socket(client);
        freeval(client);
        if (!ok)
            return (value_t *)NULL;
        return newboolval(true);
    });
    if (!task) {
        close_socket(client);
        freeval(client);
        return NULL;
    }
    return new_task_value(std::move(task));
}


} // namespace http_internal
} // namespace ski
