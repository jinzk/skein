#include "http_capabilities.h"

#include "builtin_enum.h"
#include "http_header.h"
#include "os_info_builtin.h"
#include "text_internal.h"

#include <cstring>
#include <string>

namespace ski {
namespace http_internal {

namespace {

using ski::builtins_internal::lower_ascii;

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

} // namespace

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



} // namespace http_internal
} // namespace ski
