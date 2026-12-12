#include "http1_client_util.h"

#include "compression.h"
#include "http_async.h"
#include "builtins_io.h"
#include "io_options.h"
#include "net_internal.h"
#include "fiber.h"
#include "http_header.h"
#include "symbol.h"
#include "text_internal.h"

#include <cstring>
#include <vector>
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

std::string hex_size(std::size_t size) {
    char buffer[2 * sizeof(std::size_t) + 1];
    static const char digits[] = "0123456789abcdef";
    std::size_t pos = sizeof(buffer) - 1;
    buffer[pos] = '\0';
    if (size == 0)
        buffer[--pos] = '0';
    while (size) {
        buffer[--pos] = digits[size & 0xf];
        size >>= 4;
    }
    return std::string(buffer + pos);
}

bool write_stream_data(value_t *stream, const std::string &data,
                       long long timeout_ms, bool async) {
    if (async)
        return async_write(stream, data, timeout_ms);
    std::vector<value_t *> args;
    args.push_back(dupval(stream));
    args.push_back(newbytesval(data));
    args.push_back(io_timeout_options(timeout_ms));
    value_t *written = call_io_builtin(B_io_write_all, args);
    bool ok = written != NULL;
    if (written)
        freeval(written);
    for (value_t *arg : args)
        freeval(arg);
    return ok;
}

bool write_chunked_body(value_t *stream, const generator_ptr &generator,
                        long long timeout_ms, bool async) {
    for (;;) {
        value_t *value = NULL;
        bool done = false;
        if (!generator_next_value(generator, NULL, value, done))
            return false;
        if (done) {
            freeval(value);
            break;
        }
        std::string chunk;
        if (value) {
            if (value->type == T_string)
                chunk = ((string_value_t *)value)->value;
            else if (value->type == T_bytes)
                chunk = ((bytes_value_t *)value)->value;
            else {
                freeval(value);
                yyerror("std.http: body_stream must yield string or bytes");
                return false;
            }
            freeval(value);
        }
        if (chunk.empty())
            continue;
        std::string frame = hex_size(chunk.size()) + "\r\n" + chunk + "\r\n";
        if (!write_stream_data(stream, frame, timeout_ms, async))
            return false;
    }
    return write_stream_data(stream, "0\r\n\r\n", timeout_ms, async);
}

bool is_redirect_status(int status) {
    return status == 301 || status == 302 || status == 303 ||
           status == 307 || status == 308;
}

value_t *redirect_headers(value_t *headers, bool cross_origin) {
    value_t *output = (value_t *)newdictval();
    if (!headers || headers->type != T_dict)
        return output;
    dict_value_t *dict = (dict_value_t *)headers;
    for (size_t i = 0; i < dict->payload->items.size(); ++i) {
        value_t *key = dict->payload->items[i].first;
        value_t *value = dict->payload->items[i].second;
        if (key->type != T_string || value->type != T_string)
            continue;
        std::string name = lower_ascii(((string_value_t *)key)->value);
        if (name == "host" || name == "content-length" ||
            name == "transfer-encoding" || name == "connection" ||
            name == "upgrade" ||
            (cross_origin && (name == "authorization" || name == "cookie")))
            continue;
        dict_set(output, name, dupval(value));
    }
    return output;
}

} // namespace http_internal
} // namespace ski
