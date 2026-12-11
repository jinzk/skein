#include "http_response.h"

#include "http_header.h"
#include "http_enum.h"
#include "cookie.h"
#include "builtins_io.h"
#include "io_options.h"
#include "net_internal.h"
#include "text_internal.h"
#include "json.h"
#include "symbol.h"

#include <cstring>
#include <string>

namespace ski {
namespace http_internal {

namespace {

using ski::builtins_internal::free_args;
using ski::builtins_internal::lower_ascii;

value_t *call_io(int functype, std::vector<value_t *> args) {
    value_t *result = call_io_builtin(functype, args);
    free_args(args);
    return result;
}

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

value_t *json_response_value(long long status, value_t *value,
                             value_t *headers, std::string &error) {
    std::string text = json_stringify_text(value, error);
    if (!error.empty())
        return NULL;
    value_t *response = (value_t *)newdictval();
    dict_set(response, "status", newintval(status));
    value_t *out_headers =
        headers && headers->type == T_dict ? dupval(headers)
                                          : (value_t *)newdictval();
    if (!header_exists(out_headers, "Content-Type"))
        dict_set(out_headers, "Content-Type",
                 newstrval("application/json; charset=utf-8"));
    dict_set(response, "headers", out_headers);
    dict_set(response, "body", newstrval(text.c_str()));
    return response;
}

value_t *json_error_response(long long status, const std::string &code,
                             const std::string &message,
                             const std::string &request_id) {
    value_t *error_object = (value_t *)newdictval();
    dict_set(error_object, "code", newstrval(code.c_str()));
    dict_set(error_object, "message", newstrval(message.c_str()));
    if (!request_id.empty())
        dict_set(error_object, "request_id", newstrval(request_id.c_str()));
    value_t *body = (value_t *)newdictval();
    dict_set(body, "error", error_object);
    std::string error;
    value_t *response = json_response_value(status, body, NULL, error);
    freeval(body);
    if (response && !request_id.empty()) {
        value_t *headers = dict_get(response, "headers");
        if (headers && headers->type == T_dict)
            dict_set(headers, "X-Request-Id", newstrval(request_id.c_str()));
    }
    return response;
}

value_t *http_json_response(const std::vector<value_t *> &args) {
    if (args.size() < 2 || args.size() > 3) {
        yyerror("std.http.json_response expects 2 or 3 arguments, got %d",
                (int)args.size());
        return NULL;
    }
    if (!args[0] || args[0]->type != T_int) {
        yyerror("std.http.json_response status must be an integer, got %s",
                args[0] ? typename_of(args[0]) : "null");
        return NULL;
    }
    long long status = ((int_value_t *)args[0])->value;
    if (status < 100 || status > 999) {
        yyerror("std.http.json_response status must be in 100..999");
        return NULL;
    }
    if (args.size() == 3 && args[2] && args[2]->type != T_dict &&
        args[2]->type != T_null) {
        yyerror("std.http.json_response headers must be a dict, got %s",
                typename_of(args[2]));
        return NULL;
    }
    std::string error;
    value_t *response = json_response_value(
        status, args[1],
        args.size() == 3 && args[2] && args[2]->type == T_dict ? args[2]
                                                               : NULL,
        error);
    if (!response)
        yyerror("std.http.json_response: %s", error.c_str());
    return response;
}

value_t *http_json_error(const std::vector<value_t *> &args) {
    if (args.size() < 3 || args.size() > 4) {
        yyerror("std.http.json_error expects 3 or 4 arguments, got %d",
                (int)args.size());
        return NULL;
    }
    if (!args[0] || args[0]->type != T_int) {
        yyerror("std.http.json_error status must be an integer, got %s",
                args[0] ? typename_of(args[0]) : "null");
        return NULL;
    }
    long long status = ((int_value_t *)args[0])->value;
    if (status < 100 || status > 999) {
        yyerror("std.http.json_error status must be in 100..999");
        return NULL;
    }
    if (!args[1] || args[1]->type != T_string ||
        !args[2] || args[2]->type != T_string) {
        yyerror("std.http.json_error expects string code and message");
        return NULL;
    }
    value_t *error_object = (value_t *)newdictval();
    dict_set(error_object, "code",
             newstrval(((string_value_t *)args[1])->value));
    dict_set(error_object, "message",
             newstrval(((string_value_t *)args[2])->value));
    if (args.size() == 4 && args[3] && args[3]->type != T_null)
        dict_set(error_object, "details", dupval(args[3]));
    value_t *body = (value_t *)newdictval();
    dict_set(body, "error", error_object);
    std::string error;
    value_t *response = json_response_value(status, body, NULL, error);
    freeval(body);
    if (!response)
        yyerror("std.http.json_error: %s", error.c_str());
    return response;
}

value_t *http_set_cookie(const std::vector<value_t *> &args) {
    if (args.size() < 2 || args.size() > 3) {
        yyerror("std.http.set_cookie expects 2 or 3 arguments, got %d",
                (int)args.size());
        return NULL;
    }
    if (!args[0] || args[0]->type != T_string) {
        yyerror("std.http.set_cookie name must be a string");
        return NULL;
    }
    bool delete_cookie = false;
    std::string value;
    if (!args[1] || args[1]->type == T_null) {
        delete_cookie = true;
    } else if (args[1]->type == T_string) {
        value = ((string_value_t *)args[1])->value;
    } else {
        yyerror("std.http.set_cookie value must be a string or null");
        return NULL;
    }

    std::string path = "/";
    std::string domain;
    long long max_age = delete_cookie ? 0 : -1;
    bool secure = false;
    bool http_only = false;
    std::string same_site;
    if (args.size() == 3 && args[2] && args[2]->type != T_null) {
        if (args[2]->type != T_dict) {
            yyerror("std.http.set_cookie options must be a dict");
            return NULL;
        }
        value_t *option = dict_get(args[2], "path");
        if (option && option->type != T_null) {
            if (option->type != T_string) {
                yyerror("std.http.set_cookie path must be a string");
                return NULL;
            }
            path = ((string_value_t *)option)->value;
        }
        option = dict_get(args[2], "domain");
        if (option && option->type != T_null) {
            if (option->type != T_string) {
                yyerror("std.http.set_cookie domain must be a string");
                return NULL;
            }
            domain = ((string_value_t *)option)->value;
        }
        option = dict_get(args[2], "max_age");
        if (option && option->type != T_null) {
            if (option->type != T_int) {
                yyerror("std.http.set_cookie max_age must be an int");
                return NULL;
            }
            max_age = ((int_value_t *)option)->value;
        }
        option = dict_get(args[2], "secure");
        if (option && option->type != T_null) {
            if (option->type != T_bool) {
                yyerror("std.http.set_cookie secure must be a bool");
                return NULL;
            }
            secure = ((bool_value_t *)option)->value;
        }
        option = dict_get(args[2], "http_only");
        if (option && option->type != T_null) {
            if (option->type != T_bool) {
                yyerror("std.http.set_cookie http_only must be a bool");
                return NULL;
            }
            http_only = ((bool_value_t *)option)->value;
        }
        option = dict_get(args[2], "same_site");
        if (option && option->type != T_null) {
            if (!http_same_site_name_from_enum(option, same_site)) {
                yyerror("std.http.set_cookie same_site must be "
                        "std.http.SameSite");
                return NULL;
            }
        }
    }

    std::string header = cookie_set_header(
        ((string_value_t *)args[0])->value, value, path, domain, max_age,
        secure, http_only, same_site);
    if (header.empty()) {
        yyerror("std.http.set_cookie received an invalid name, value or "
                "option");
        return NULL;
    }
    return newstrval(header.c_str());
}

value_t *http_upgrade(const std::vector<value_t *> &args) {
    if (args.size() < 1 || args.size() > 2 || args[0]->type != T_dict) {
        yyerror("std.http.upgrade expects a request and optional headers");
        return NULL;
    }
    value_t *socket = dict_get(args[0], "socket");
    if (!socket) {
        yyerror("std.http.upgrade expects an HTTP request handle");
        return NULL;
    }
    value_t *headers = args.size() == 2 ? args[1] : NULL;
    if (headers && headers->type != T_dict && headers->type != T_null) {
        yyerror("std.http.upgrade headers must be a dict or null");
        return NULL;
    }

    std::string upgrade = header_value(headers, "Upgrade");
    if (upgrade.empty())
        upgrade = header_value(dict_get(args[0], "headers"), "Upgrade");
    if (upgrade.empty()) {
        yyerror("std.http.upgrade requires an Upgrade header");
        return NULL;
    }

    std::string response = "HTTP/1.1 101 Switching Protocols\r\n";
    response += "Connection: Upgrade\r\n";
    response += "Upgrade: ";
    response += upgrade;
    response += "\r\n";
    if (headers && headers->type == T_dict) {
        dict_value_t *dict = (dict_value_t *)headers;
        for (size_t i = 0; i < dict->payload->items.size(); ++i) {
            value_t *key = dict->payload->items[i].first;
            value_t *value = dict->payload->items[i].second;
            if (key->type != T_string || value->type != T_string) {
                yyerror("std.http.upgrade header names and values must be "
                        "strings");
                return NULL;
            }
            std::string name = ((string_value_t *)key)->value;
            std::string lower = lower_ascii(name);
            if (lower == "connection" || lower == "upgrade" ||
                lower == "content-length" ||
                lower == "transfer-encoding")
                continue;
            response += name;
            response += ": ";
            response += ((string_value_t *)value)->value;
            response += "\r\n";
        }
    }
    response += "\r\n";

    std::vector<value_t *> write_args;
    write_args.push_back(dupval(socket));
    write_args.push_back(newbytesval(response));
    write_args.push_back(io_timeout_options(0));
    value_t *written = call_io(B_io_write_all, write_args);
    if (!written)
        return NULL;
    freeval(written);
    return dupval(socket);
}

value_t *http_close(const std::vector<value_t *> &args) {
    if (args.size() != 1 || args[0]->type != T_dict) {
        yyerror("std.http.close expects a server or request handle");
        return NULL;
    }
    value_t *socket = dict_get(args[0], "socket");
    if (!socket) {
        yyerror("std.http.close expects a std.http handle");
        return NULL;
    }
    std::vector<value_t *> close_args;
    close_args.push_back(dupval(socket));
    value_t *closed = call_io(B_io_close, close_args);
    if (!closed)
        return NULL;
    return closed;
}

} // namespace http_internal
} // namespace ski
