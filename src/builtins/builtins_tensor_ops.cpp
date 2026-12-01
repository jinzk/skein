#include "builtins_tensor_internal.h"

using namespace tensor_builtin;

namespace {

struct value_t *apply_binary(int functype, struct value_t *left,
                             struct value_t *right, tensor_binary_kind op) {
    struct tensor_value_t *a = require_tensor(functype, left);
    struct tensor_value_t *b = require_tensor(functype, right);
    if (!a || !b)
        return NULL;
    tensor_error error;
    const tensor_storage_ptr &left_storage = tensor_storage_of(a);
    const tensor_storage_ptr &right_storage = tensor_storage_of(b);
    if (!left_storage || !right_storage) {
        error.set("tensor.shape", "cannot operate on an empty tensor");
        return raise_tensor_error(error);
    }
    tensor_storage_ptr result;
    if (!tensor_binary_op(left_storage, right_storage, op, &result, &error))
        return raise_tensor_error(error);
    return newtensorval(std::move(result));
}

struct value_t *apply_reduction(int functype, struct value_t *value,
                                tensor_reduction_op op) {
    struct tensor_value_t *tensor = require_tensor(functype, value);
    if (!tensor)
        return NULL;
    tensor_error error;
    const tensor_storage_ptr &storage = tensor_storage_of(tensor);
    if (!storage) {
        error.set("tensor.shape", "cannot reduce an empty tensor");
        return raise_tensor_error(error);
    }
    tensor_number result;
    if (!tensor_reduce(storage, op, &result, &error))
        return raise_tensor_error(error);
    if (result.is_int)
        return newintval((long long)result.integer);
    return newfloatval(result.real);
}

} // namespace

struct value_t *call_tensor_ops_builtin(
    int functype, const std::vector<struct value_t *> &args) {
    tensor_error error;
    switch (functype) {
        case B_tensor_add:
        case B_tensor_sub:
        case B_tensor_mul:
        case B_tensor_div: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            tensor_binary_kind op = TENSOR_ADD;
            if (functype == B_tensor_sub)
                op = TENSOR_SUB;
            else if (functype == B_tensor_mul)
                op = TENSOR_MUL;
            else if (functype == B_tensor_div)
                op = TENSOR_DIV;
            return apply_binary(functype, args[0], args[1], op);
        }
        case B_tensor_neg: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            tensor_error error;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage) {
                error.set("tensor.shape", "cannot negate an empty tensor");
                return raise_tensor_error(error);
            }
            tensor_storage_ptr result;
            if (!tensor_neg(storage, &result, &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_scale: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            if (!is_numeric(args[1])) {
                yyerror("%s expects a numeric factor, got %s",
                        tensor_builtin_name(functype), typename_of(args[1]));
                return NULL;
            }
            tensor_error error;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage) {
                error.set("tensor.shape", "cannot scale an empty tensor");
                return raise_tensor_error(error);
            }
            const bool factor_is_int = args[1]->type == T_int;
            const long long int_factor =
                factor_is_int ? ((struct int_value_t *)args[1])->value : 0;
            tensor_storage_ptr result;
            if (!tensor_scale(storage, as_double(args[1]), factor_is_int,
                              (std::int64_t)int_factor, &result, &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_sum:
        case B_tensor_mean:
        case B_tensor_min:
        case B_tensor_max: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            tensor_reduction_op op = TENSOR_SUM;
            if (functype == B_tensor_mean)
                op = TENSOR_MEAN;
            else if (functype == B_tensor_min)
                op = TENSOR_MIN;
            else if (functype == B_tensor_max)
                op = TENSOR_MAX;
            return apply_reduction(functype, args[0], op);
        }
        case B_tensor_matmul: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            struct tensor_value_t *left = require_tensor(functype, args[0]);
            struct tensor_value_t *right = require_tensor(functype, args[1]);
            if (!left || !right)
                return NULL;
            tensor_error error;
            const tensor_storage_ptr &left_storage = tensor_storage_of(left);
            const tensor_storage_ptr &right_storage = tensor_storage_of(right);
            if (!left_storage || !right_storage) {
                error.set("tensor.shape", "cannot multiply an empty tensor");
                return raise_tensor_error(error);
            }
            tensor_storage_ptr result;
            if (!tensor_matmul(left_storage, right_storage, &result, &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_equal:
        case B_tensor_all_close: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            struct tensor_value_t *left = require_tensor(functype, args[0]);
            struct tensor_value_t *right = require_tensor(functype, args[1]);
            if (!left || !right)
                return NULL;
            const tensor_storage_ptr &left_storage = tensor_storage_of(left);
            const tensor_storage_ptr &right_storage = tensor_storage_of(right);
            if (!left_storage || !right_storage)
                return newboolval(left_storage == right_storage);
            const bool equal =
                functype == B_tensor_equal
                    ? tensor_equal(*left_storage, *right_storage)
                    : tensor_all_close(*left_storage, *right_storage, 1e-5,
                                       1e-8);
            return newboolval(equal);
        }
        default:
            yyerror("unknown built-in function %d", functype);
            return NULL;
    }
}
