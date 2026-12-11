#include "http_cookie.h"

#include "cookie.h"
#include "http_header.h"
#include "symbol.h"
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

value_t *cookies_from_header_values(value_t *header_values) {
    value_t *cookies = (value_t *)newdictval();
    if (!header_values || header_values->type != T_dict)
        return cookies;

    auto add_cookie_header = [&](const std::string &header) {
        size_t start = 0;
        while (start <= header.size()) {
            size_t end = header.find(';', start);
            if (end == std::string::npos)
                end = header.size();
            std::string part = trim_header_text(
                header.substr(start, end - start));
            size_t equals = part.find('=');
            if (equals != std::string::npos) {
                std::string name = trim_header_text(part.substr(0, equals));
                std::string value =
                    trim_header_text(part.substr(equals + 1));
                if (!name.empty()) {
                    if (value.size() >= 2 && value.front() == '"' &&
                        value.back() == '"')
                        value = value.substr(1, value.size() - 2);
                    dict_set(cookies, name, newstrval(value.c_str()));
                }
            }
            if (end == header.size())
                break;
            start = end + 1;
        }
    };

    value_t *value = dict_get(header_values, "cookie");
    if (value && value->type == T_string) {
        add_cookie_header(((string_value_t *)value)->value);
    } else if (value && value->type == T_list) {
        list_value_t *list = (list_value_t *)value;
        for (value_t *item : list->payload->items)
            if (item && item->type == T_string)
                add_cookie_header(((string_value_t *)item)->value);
    }
    return cookies;
}

value_t *set_cookie_list(const std::vector<http1::header> &headers) {
    value_t *list = (value_t *)newlistval();
    list_value_t *items = (list_value_t *)list;
    for (size_t i = 0; i < headers.size(); ++i) {
        if (lower_ascii(headers[i].name) != "set-cookie")
            continue;
        items->payload->items.push_back(
            newstrval(headers[i].value.c_str()));
    }
    return list;
}

value_t *http_cookies(const std::vector<value_t *> &args) {
    if (args.size() != 1 || args[0]->type != T_dict) {
        yyerror("std.http.cookies expects an HTTP response");
        return NULL;
    }
    value_t *list = dict_get(args[0], "set_cookie");
    value_t *output = (value_t *)newlistval();
    if (!list || list->type != T_list)
        return output;
    list_value_t *source = (list_value_t *)list;
    list_value_t *target = (list_value_t *)output;
    for (size_t i = 0; i < source->payload->items.size(); ++i) {
        value_t *raw = source->payload->items[i];
        if (!raw || raw->type != T_string)
            continue;
        bool ok = false;
        value_t *cookie = parse_cookie_header(
            ((string_value_t *)raw)->value, std::string(), std::string(),
            ok);
        if (ok)
            target->payload->items.push_back(cookie);
        else
            freeval(cookie);
    }
    return output;
}

} // namespace http_internal
} // namespace ski
