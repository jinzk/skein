#ifndef SKI_BUILTIN_REGISTRY_H
#define SKI_BUILTIN_REGISTRY_H

#include <cstddef>
#include <cstdint>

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
};

const builtin_spec *builtin_specs(std::size_t &count);
const builtin_spec *find_builtin_spec(int id);

} // namespace builtins
} // namespace ski

#endif
