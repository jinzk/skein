#ifndef SKI_BUILTIN_REGISTRY_H
#define SKI_BUILTIN_REGISTRY_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "std_layers.h"

namespace ski {
namespace builtins {

enum class builtin_kind : uint8_t {
    Any,
    Number,
    Int,
    Bool,
    String,
    Bytes,
    Char,
    Byte,
};

struct builtin_signature {
    uint8_t arity = 0;
    builtin_kind args[3] = {builtin_kind::Any, builtin_kind::Any,
                            builtin_kind::Any};
    builtin_kind result = builtin_kind::Any;
};

struct builtin_spec {
    int id;
    const char *module;
    const char *name;
    /* Null keeps the hand-written typecheck path for this builtin. */
    const builtin_signature *signature;
    stdlib::std_feature feature = stdlib::std_feature::always;
};

struct builtin_module_spec {
    const char *name;        /* private key, for example "_math" */
    const char *public_name; /* public module, for example "std.math" */
};

const builtin_spec *builtin_specs(std::size_t &count);
const builtin_spec *find_builtin_spec(int id);
const builtin_module_spec *find_builtin_module(const char *name);
/* Look up a migrated builtin by its user-visible std path, for example
 * "std.math.sqrt". Returns null for custom/special paths. */
const builtin_spec *find_builtin_spec_path(const char *path);
/* Verify that descriptors sharing an ID never declare conflicting simple
 * signatures. Returns false and fills `error` on a conflict. */
bool validate_builtin_specs(std::string &error);

} // namespace builtins
} // namespace ski

#endif
