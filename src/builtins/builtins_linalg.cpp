#include "builtins_internal.h"

#include "tensor_linalg.h"
#include "tensor_op.h"

#include <string>
#include <utility>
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
            tensor_bound_op_ptr backend = tensor_op_backend_get(
                "det", tensor_dtype_name(storage->dtype));
            if (backend) {
                std::vector<tensor_storage_ptr> inputs{storage};
                std::vector<tensor_storage_ptr> outputs;
                tensor_op_options options;
                tensor_error error;
                if (!tensor_op_call_bound(backend, inputs, options, &outputs,
                                          &error))
                    return raise_linalg_error(error);
                if (outputs.size() != 1 || !outputs[0]) {
                    error.set("tensor.op_invalid",
                              "det backend must return one tensor");
                    return raise_linalg_error(error);
                }
                return newfloatval(tensor_read_double(*outputs[0], 0));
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
        case B_linalg_solve: {
            if (args.size() != 2) {
                yyerror("std._linalg.solve expects 2 arguments, got %d",
                        (int)args.size());
                return NULL;
            }
            struct tensor_value_t *left =
                require_tensor(args[0], "std._linalg.solve");
            struct tensor_value_t *right =
                require_tensor(args[1], "std._linalg.solve");
            if (!left || !right)
                return NULL;
            const tensor_storage_ptr &left_storage = left->value.read();
            const tensor_storage_ptr &right_storage = right->value.read();
            if (!left_storage || !right_storage) {
                tensor_error error;
                error.set("tensor.shape", "cannot solve an empty tensor");
                return raise_linalg_error(error);
            }
            tensor_bound_op_ptr backend = tensor_op_backend_get(
                "solve", tensor_dtype_name(left_storage->dtype));
            if (backend) {
                std::vector<tensor_storage_ptr> inputs{left_storage,
                                                       right_storage};
                std::vector<tensor_storage_ptr> outputs;
                tensor_op_options options;
                tensor_error error;
                if (!tensor_op_call_bound(backend, inputs, options, &outputs,
                                          &error))
                    return raise_linalg_error(error);
                if (outputs.size() != 1) {
                    error.set("tensor.op_invalid",
                              "solve backend must return one tensor");
                    return raise_linalg_error(error);
                }
                return newtensorval(std::move(outputs[0]));
            }
            tensor_error error;
            tensor_lu factor;
            if (!tensor_lu_factor(left_storage, &factor, &error))
                return raise_linalg_error(error);
            tensor_storage_ptr result;
            if (!tensor_lu_solve(factor, right_storage, &result, &error))
                return raise_linalg_error(error);
            return newtensorval(std::move(result));
        }
        case B_linalg_inverse: {
            if (args.size() != 1) {
                yyerror("std._linalg.inverse expects 1 argument, got %d",
                        (int)args.size());
                return NULL;
            }
            struct tensor_value_t *value =
                require_tensor(args[0], "std._linalg.inverse");
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = value->value.read();
            if (!storage) {
                tensor_error error;
                error.set("tensor.shape", "cannot invert an empty tensor");
                return raise_linalg_error(error);
            }
            tensor_bound_op_ptr backend = tensor_op_backend_get(
                "inverse", tensor_dtype_name(storage->dtype));
            if (backend) {
                std::vector<tensor_storage_ptr> inputs{storage};
                std::vector<tensor_storage_ptr> outputs;
                tensor_op_options options;
                tensor_error error;
                if (!tensor_op_call_bound(backend, inputs, options, &outputs,
                                          &error))
                    return raise_linalg_error(error);
                if (outputs.size() != 1) {
                    error.set("tensor.op_invalid",
                              "inverse backend must return one tensor");
                    return raise_linalg_error(error);
                }
                return newtensorval(std::move(outputs[0]));
            }
            tensor_error error;
            tensor_lu factor;
            if (!tensor_lu_factor(storage, &factor, &error))
                return raise_linalg_error(error);
            tensor_storage_ptr result;
            if (!tensor_lu_inverse(factor, &result, &error))
                return raise_linalg_error(error);
            return newtensorval(std::move(result));
        }
        case B_linalg_qr: {
            if (args.size() != 1) {
                yyerror("std._linalg.qr expects 1 argument, got %d",
                        (int)args.size());
                return NULL;
            }
            struct tensor_value_t *value =
                require_tensor(args[0], "std._linalg.qr");
            if (!value)
                return NULL;
            tensor_storage_ptr q;
            tensor_storage_ptr r;
            tensor_error error;
            if (!tensor_qr(value->value.read(), &q, &r, &error))
                return raise_linalg_error(error);
            struct list_value_t *out = newlistval();
            out->payload->items.push_back(newtensorval(std::move(q)));
            out->payload->items.push_back(newtensorval(std::move(r)));
            return (struct value_t *)out;
        }
        case B_linalg_svd: {
            if (args.size() != 1) {
                yyerror("std._linalg.svd expects 1 argument, got %d",
                        (int)args.size());
                return NULL;
            }
            struct tensor_value_t *value =
                require_tensor(args[0], "std._linalg.svd");
            if (!value)
                return NULL;
            tensor_storage_ptr u;
            tensor_storage_ptr s;
            tensor_storage_ptr vt;
            tensor_error error;
            if (!tensor_svd(value->value.read(), &u, &s, &vt, &error))
                return raise_linalg_error(error);
            struct list_value_t *out = newlistval();
            out->payload->items.push_back(newtensorval(std::move(u)));
            out->payload->items.push_back(newtensorval(std::move(s)));
            out->payload->items.push_back(newtensorval(std::move(vt)));
            return (struct value_t *)out;
        }
        case B_linalg_cholesky: {
            if (args.size() != 1) {
                yyerror("std._linalg.cholesky expects 1 argument, got %d",
                        (int)args.size());
                return NULL;
            }
            struct tensor_value_t *value =
                require_tensor(args[0], "std._linalg.cholesky");
            if (!value)
                return NULL;
            tensor_storage_ptr result;
            tensor_error error;
            if (!tensor_cholesky(value->value.read(), &result, &error))
                return raise_linalg_error(error);
            return newtensorval(std::move(result));
        }
        case B_linalg_lstsq: {
            if (args.size() != 2) {
                yyerror("std._linalg.lstsq expects 2 arguments, got %d",
                        (int)args.size());
                return NULL;
            }
            struct tensor_value_t *left =
                require_tensor(args[0], "std._linalg.lstsq");
            struct tensor_value_t *right =
                require_tensor(args[1], "std._linalg.lstsq");
            if (!left || !right)
                return NULL;
            tensor_storage_ptr result;
            tensor_error error;
            if (!tensor_lstsq(left->value.read(), right->value.read(),
                              &result, &error))
                return raise_linalg_error(error);
            return newtensorval(std::move(result));
        }
        case B_linalg_identity: {
            if (args.size() < 1 || args.size() > 2) {
                yyerror("std._linalg.identity expects 1 or 2 arguments, got %d",
                        (int)args.size());
                return NULL;
            }
            if (!args[0] || args[0]->type != T_int ||
                ((struct int_value_t *)args[0])->value < 0) {
                tensor_error error;
                error.set("tensor.shape",
                          "identity size must be a non-negative integer");
                return raise_linalg_error(error);
            }
            tensor_dtype dtype = TENSOR_F64;
            if (args.size() == 2) {
                if (!args[1] || args[1]->type != T_string) {
                    tensor_error error;
                    error.set("tensor.dtype_mismatch",
                              "identity dtype must be a string");
                    return raise_linalg_error(error);
                }
                const char *name = ((struct string_value_t *)args[1])->value;
                if (!tensor_dtype_parse(name, &dtype)) {
                    tensor_error error;
                    error.set("tensor.unsupported_dtype",
                              std::string("unsupported tensor dtype: ") +
                                  (name ? name : ""));
                    return raise_linalg_error(error);
                }
            }
            tensor_error error;
            tensor_storage_ptr result;
            if (!tensor_identity(
                    dtype, (std::size_t)((struct int_value_t *)args[0])->value,
                    &result, &error))
                return raise_linalg_error(error);
            return newtensorval(std::move(result));
        }
        case B_linalg_diag: {
            if (args.size() != 1) {
                yyerror("std._linalg.diag expects 1 argument, got %d",
                        (int)args.size());
                return NULL;
            }
            struct tensor_value_t *value =
                require_tensor(args[0], "std._linalg.diag");
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = value->value.read();
            if (!storage) {
                tensor_error error;
                error.set("tensor.shape", "cannot build diag from an empty tensor");
                return raise_linalg_error(error);
            }
            tensor_error error;
            tensor_storage_ptr result;
            if (!tensor_diag(storage, &result, &error))
                return raise_linalg_error(error);
            return newtensorval(std::move(result));
        }
        default:
            yyerror("unknown built-in function %d", functype);
            return NULL;
    }
}
