#include "typecheck_generic.h"

#include "ast.h"
#include "diagnostics.h"

namespace ski {
namespace typecheck {

thread_local std::unordered_map<std::string, GenericFunctionMeta>
    g_generic_function_params;
thread_local std::unordered_map<std::string, GenericTypeMeta>
    g_generic_type_meta;

std::vector<struct type_constraint *> generic_type_arg_constraints(
    const struct generic_type_arg *args) {
    std::vector<struct type_constraint *> constraints;
    for (const struct generic_type_arg *arg = args; arg; arg = arg->next)
        constraints.push_back(arg->type);
    return constraints;
}

std::string generator_identity(const struct funcdef *def) {
    std::string key = diag_current_package_name();
    key += '|';
    if (def && def->name && *def->name) {
        key += def->name;
    } else {
        key += std::to_string(def && def->ast ? def->ast->line : 0);
        key += ':';
        key += std::to_string(def && def->ast ? def->ast->column : 0);
    }
    return key;
}

std::string generator_identity(const struct function_code *code) {
    std::string key = code ? code->package : "";
    key += '|';
    if (code && !code->name.empty()) {
        key += code->name;
    } else {
        key += std::to_string(code ? code->def_line : 0);
        key += ':';
        key += std::to_string(code ? code->def_column : 0);
    }
    return key;
}

std::string generator_location_identity(const struct funcdef *def) {
    std::string key = diag_current_package_name();
    key += '|';
    key += std::to_string(def && def->ast ? def->ast->line : 0);
    key += ':';
    key += std::to_string(def && def->ast ? def->ast->column : 0);
    return key;
}

std::string generator_location_identity(const struct function_code *code) {
    std::string key = code ? code->package : "";
    key += '|';
    key += std::to_string(code ? code->def_line : 0);
    key += ':';
    key += std::to_string(code ? code->def_column : 0);
    return key;
}

} // namespace typecheck
} // namespace ski
