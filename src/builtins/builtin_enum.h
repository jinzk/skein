#ifndef SKEIN_BUILTIN_ENUM_H
#define SKEIN_BUILTIN_ENUM_H

#include <string>

struct value_t;
struct enum_def;

/* Runtime helpers for builtins that accept closed-set std enums. */
bool builtin_enum_arg(struct value_t *value, const char *package,
                      const char *name, int &variant);
bool builtin_enum_arg_name(struct value_t *value, const char *package,
                           const char *name, std::string &variant_name);
bool builtin_enum_variant_index(const char *package, const char *name,
                                const char *variant, int &index);
struct value_t *builtin_enum_value(const char *package, const char *name,
                                   const char *variant);
std::string builtin_enum_variant_name(const struct value_t *value);

#endif
