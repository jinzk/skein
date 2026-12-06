#ifndef SKEIN_BUILTINS_TENSOR_INTERNAL_H
#define SKEIN_BUILTINS_TENSOR_INTERNAL_H

#include "builtins_internal.h"
#include "tensor.h"
#include "value_ops.h"

#include <vector>

const char *tensor_builtin_name(int functype);

struct value_t *call_tensor_storage_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_tensor_ops_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_tensor_core_builtin(
    int functype, const std::vector<struct value_t *> &args);

namespace tensor_builtin {

inline struct value_t *raise_tensor_error(const tensor_error &error) {
    if (g_interrupted)
        return NULL;
    eval_raise(newerrorval(error.failed() ? error.kind : "tensor.error",
                           error.failed() ? error.message
                                          : "tensor operation failed"));
    return NULL;
}

inline bool check_arity(int functype, std::size_t actual,
                        std::size_t expected) {
    if (actual == expected)
        return true;
    yyerror("%s expects %d argument(s), got %d", tensor_builtin_name(functype),
            (int)expected, (int)actual);
    return false;
}

inline bool check_arity_range(int functype, std::size_t actual,
                              std::size_t minimum, std::size_t maximum) {
    if (actual >= minimum && actual <= maximum)
        return true;
    yyerror("%s expects %d to %d arguments, got %d",
            tensor_builtin_name(functype), (int)minimum, (int)maximum,
            (int)actual);
    return false;
}

inline struct tensor_value_t *require_tensor(int functype,
                                            struct value_t *value) {
    if (value && value->type == T_tensor)
        return (struct tensor_value_t *)value;
    yyerror("%s expects a tensor, got %s", tensor_builtin_name(functype),
            typename_of(value));
    return NULL;
}

inline const tensor_storage_ptr &tensor_storage_of(
    struct tensor_value_t *value) {
    static const tensor_storage_ptr empty;
    return value ? value->value.read() : empty;
}

} // namespace tensor_builtin

#endif
