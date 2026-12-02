#include "builtins_internal.h"

#include "tensor_linalg.h"

#include <string>
#include <vector>

namespace {

struct value_t *raise_linalg_error(const tensor_error &error) {
    if (g_interrupted)
        return NULL;
    eval_raise(newerrorval(error.failed() ? error.kind : "linalg.error",
                           error.failed() ? error.message
                                          : "linear algebra operation failed"));
    return NULL;
}

struct tensor_value_t *require_tensor(struct value_t *value,
                                      const char *operation) {
    if (value && value->type == T_tensor)
        return (struct tensor_value_t *)value;
    yyerror("%s expects a tensor, got %s", operation, typename_of(value));
    return NULL;
}

} // namespace

struct value_t *call_linalg_builtin(
    int functype, const std::vector<struct value_t *> &args) {
    switch (functype) {
        case B_linalg_det: {
            if (args.size() != 1) {
                yyerror("std._linalg.det expects 1 argument, got %d",
                        (int)args.size());
                return NULL;
            }
            struct tensor_value_t *value =
                require_tensor(args[0], "std._linalg.det");
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = value->value.read();
            if (!storage) {
                tensor_error error;
                error.set("tensor.shape", "cannot compute det of an empty tensor");
                return raise_linalg_error(error);
            }
            tensor_error error;
            tensor_lu factor;
            if (!tensor_lu_factor(storage, &factor, &error))
                return raise_linalg_error(error);
            double determinant = 0.0;
            if (!tensor_lu_det(factor, &determinant, &error))
                return raise_linalg_error(error);
            return newfloatval(determinant);
        }
        default:
            yyerror("unknown built-in function %d", functype);
            return NULL;
    }
}
