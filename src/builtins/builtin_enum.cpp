#include "builtin_enum.h"

#include "structtype.h"
#include "valuetype.h"

bool builtin_enum_arg(struct value_t *value, const char *package,
                      const char *name, int &variant) {
    variant = -1;
    if (!value || value->type != T_enum)
        return false;
    enum_value_t *instance = (enum_value_t *)value;
    if (!instance->def || instance->def->package.empty() ||
        instance->def->name.empty())
        return false;
    if (package && instance->def->package != package)
        return false;
    if (name && instance->def->name != name)
        return false;
    if (instance->variant < 0 ||
        (size_t)instance->variant >= instance->def->variants.size())
        return false;
    variant = instance->variant;
    return true;
}

bool builtin_enum_arg_name(struct value_t *value, const char *package,
                           const char *name, std::string &variant_name) {
    int variant = -1;
    if (!builtin_enum_arg(value, package, name, variant))
        return false;
    variant_name =
        ((enum_value_t *)value)->def->variants[(size_t)variant].name;
    return true;
}

bool builtin_enum_variant_index(const char *package, const char *name,
                                const char *variant, int &index) {
    index = -1;
    if (!variant)
        return false;
    enum_def *def = structtype_find_enum_by_name(package, name, nullptr);
    if (!def)
        return false;
    index = structtype_variant_index(def, variant);
    return index >= 0;
}

struct value_t *builtin_enum_value(const char *package, const char *name,
                                   const char *variant) {
    if (!variant)
        return nullptr;
    enum_def *def = structtype_find_enum_by_name(package, name, nullptr);
    if (!def)
        return nullptr;
    int index = structtype_variant_index(def, variant);
    if (index < 0)
        return nullptr;
    return newenumval(def, index, nullptr);
}

std::string builtin_enum_variant_name(const struct value_t *value) {
    if (!value || value->type != T_enum)
        return std::string();
    const enum_value_t *instance = (const enum_value_t *)value;
    if (!instance->def || instance->variant < 0 ||
        (size_t)instance->variant >= instance->def->variants.size())
        return std::string();
    return instance->def->variants[(size_t)instance->variant].name;
}
