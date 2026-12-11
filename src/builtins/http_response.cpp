#include "http_response.h"

#include "http_header.h"
#include "json.h"
#include "symbol.h"

#include <cstring>
#include <string>

namespace ski {
namespace http_internal {

namespace {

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

} // namespace http_internal
} // namespace ski
