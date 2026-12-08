#include "builtins_script.h"

#include "eval.h"
#include "script_eval.h"
#include "valuetype.h"

#include <cstring>
#include <string>

namespace {

struct value_t *dict_value(struct value_t *dict, const char *key) {
    if (!dict || dict->type != T_dict)
        return NULL;
    struct dict_value_t *object = (struct dict_value_t *)dict;
    for (const auto &entry : object->payload->items) {
        if (!entry.first || entry.first->type != T_string)
            continue;
        if (std::strcmp(((struct string_value_t *)entry.first)->value,
                        key) == 0)
            return entry.second;
    }
    return NULL;
}

bool option_string(struct value_t *options, const char *key,
                   std::string &out) {
    struct value_t *value = dict_value(options, key);
    if (!value || value->type == T_null)
        return true;
    if (value->type != T_string)
        return false;
    out = ((struct string_value_t *)value)->value;
    return true;
}

bool option_bool(struct value_t *options, const char *key, bool &out) {
    struct value_t *value = dict_value(options, key);
    if (!value || value->type == T_null)
        return true;
    if (value->type != T_bool)
        return false;
    out = ((struct bool_value_t *)value)->value;
    return true;
}

} // namespace

struct value_t *call_script_eval_builtin(
    const std::vector<struct value_t *> &args) {
    if (args.size() < 1 || args.size() > 2) {
        yyerror("std._script.eval expects source and optional options");
        return NULL;
    }
    if (args[0]->type != T_string && args[0]->type != T_bytes) {
        yyerror("std._script.eval source must be string or bytes");
        return NULL;
    }
    std::string source;
    if (args[0]->type == T_string)
        source = ((struct string_value_t *)args[0])->value;
    else
        source = ((struct bytes_value_t *)args[0])->value;

    script_eval_options options;
    if (args.size() == 2) {
        if (args[1]->type != T_dict) {
            yyerror("std._script.eval options must be a dict");
            return NULL;
        }
        struct value_t *dict = args[1];
        if (!option_string(dict, "path", options.source_name) ||
            !option_string(dict, "source_name", options.source_name) ||
            !option_string(dict, "package", options.package_name) ||
            !option_string(dict, "module", options.module_name) ||
            !option_string(dict, "base_dir", options.base_dir) ||
            !option_bool(dict, "isolated", options.isolated_scope) ||
            !option_bool(dict, "typecheck", options.typecheck)) {
            yyerror("std._script.eval options have invalid types");
            return NULL;
        }
    }

    struct value_t *result = NULL;
    std::string error;
    if (!script_eval(source, options, result, error)) {
        eval_raise(newerrorval("script.eval", error.c_str()));
        return NULL;
    }
    return result;
}
