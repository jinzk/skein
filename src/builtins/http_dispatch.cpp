#include "http.h"

#include "builtin_ids.h"
#include "http1_client_async.h"
#include "http1_client_sync.h"
#include "http1_pool.h"
#include "http1_server_io.h"
#include "http_cookie.h"
#include "http_enum.h"
#include "http_response.h"
#include "http_server_internal.h"
#include "symbol.h"
#include "valuetype.h"

#include <string>
#include <vector>

using ski::http_internal::http_accept;
using ski::http_internal::http_accept_async;
using ski::http_internal::http_close;
using ski::http_internal::http_cookies;
using ski::http_internal::http_get;
using ski::http_internal::http_get_async;
using ski::http_internal::http_json_error;
using ski::http_internal::http_json_response;
using ski::http_internal::http_listen;
using ski::http_internal::http_listen_tls;
using ski::http_internal::http_post;
using ski::http_internal::http_post_async;
using ski::http_internal::http_protocol_name_from_enum;
using ski::http_internal::http_request;
using ski::http_internal::http_request_async;
using ski::http_internal::http_respond;
using ski::http_internal::http_respond_async;
using ski::http_internal::http_same_site_name_from_enum;
using ski::http_internal::http_set_cookie;
using ski::http_internal::http_upgrade;
using ski::http_internal::pool_shutdown;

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


