#include "http1_client_util.h"

#include "compression.h"
#include "http_header.h"
#include "symbol.h"
#include "text_internal.h"

#include <cstring>
#include <string>
#include <utility>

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

void dict_delete(value_t *dict, const std::string &key) {
    if (!dict || dict->type != T_dict)
        return;
    dict_value_t *object = (dict_value_t *)dict;
    for (size_t i = 0; i < object->payload->items.size(); ++i) {
        value_t *item_key = object->payload->items[i].first;
        if (item_key->type == T_string &&
            key == ((string_value_t *)item_key)->value) {
            freeval(object->payload->items[i].first);
            freeval(object->payload->items[i].second);
            object->payload->items.erase(
                object->payload->items.begin() + (std::ptrdiff_t)i);
            return;
        }
    }
}

} // namespace

std::string build_request(const std::string &method, const url_parts &url,
                          value_t *headers, const std::string &body,
                          bool keep_alive, bool chunked, bool upgrade) {
    std::string request;
    request += method;
    request += " ";
    request += url.path;
    request += " HTTP/1.1\r\n";

    if (!header_exists(headers, "Host")) {
        request += "Host: ";
        request += url.host;
        if (url.port != (url.tls ? 443 : 80)) {
            request += ":";
            request += std::to_string(url.port);
        }
        request += "\r\n";
    }
    if (!header_exists(headers, "Connection")) {
        if (upgrade)
            request += "Connection: Upgrade\r\n";
        else
            request += keep_alive ? "Connection: keep-alive\r\n"
                                  : "Connection: close\r\n";
    }
    if (chunked) {
        if (!header_exists(headers, "Content-Length") &&
            !header_exists(headers, "Transfer-Encoding"))
            request += "Transfer-Encoding: chunked\r\n";
    } else if (!body.empty() && !header_exists(headers, "Content-Length")) {
        request += "Content-Length: ";
        request += std::to_string(body.size());
        request += "\r\n";
    }
    std::string error;
    if (!append_headers(request, headers, error)) {
        yyerror("std.http: %s", error.c_str());
        return std::string();
    }
    request += "\r\n";
    if (!chunked)
        request += body;
    return request;
}

value_t *copy_headers(value_t *headers) {
    value_t *output = (value_t *)newdictval();
    if (!headers || headers->type != T_dict)
        return output;
    dict_value_t *dict = (dict_value_t *)headers;
    for (size_t i = 0; i < dict->payload->items.size(); ++i) {
        value_t *key = dict->payload->items[i].first;
        value_t *value = dict->payload->items[i].second;
        if (key->type == T_string && value->type == T_string)
            dict_set(output, ((string_value_t *)key)->value, dupval(value));
    }
    return output;
}

value_t *redirect_options(value_t *base, value_t *headers,
                          bool keep_body_stream) {
    value_t *output = (value_t *)newdictval();
    if (base && base->type == T_dict) {
        dict_value_t *dict = (dict_value_t *)base;
        for (size_t i = 0; i < dict->payload->items.size(); ++i) {
            value_t *key = dict->payload->items[i].first;
            value_t *value = dict->payload->items[i].second;
            if (key->type != T_string)
                continue;
            std::string name = ((string_value_t *)key)->value;
            if (name == "headers" || name == "body" ||
                name == "body_stream" || name == "follow_redirects" ||
                name == "max_redirects")
                continue;
            dict_set(output, name, dupval(value));
        }
    }
    dict_set(output, "headers", dupval(headers));
    if (keep_body_stream) {
        value_t *stream = dict_get(base, "body_stream");
        if (stream)
            dict_set(output, "body_stream", dupval(stream));
    }
    return output;
}

bool apply_response_decompression(value_t *response) {
    value_t *headers = dict_get(response, "headers");
    std::string encoding = header_value(headers, "Content-Encoding");
    if (encoding.empty() || lower_ascii(encoding) == "identity")
        return true;
    value_t *body = dict_get(response, "body");
    if (!body || body->type != T_bytes)
        return true;
    std::string output;
    std::string error;
    if (!decompress_content_encoding(
            encoding, ((bytes_value_t *)body)->value, output, error)) {
        yyerror("std.http: %s", error.c_str());
        return false;
    }
    dict_set(response, "body", newbytesval(output));
    dict_set(response, "decompressed", newboolval(true));
    if (headers && headers->type == T_dict) {
        dict_delete(headers, "Content-Encoding");
        dict_delete(headers, "Content-Length");
        dict_set(headers, "Content-Length",
                 newstrval(std::to_string(output.size()).c_str()));
    }
    return true;
}

} // namespace http_internal
} // namespace ski
