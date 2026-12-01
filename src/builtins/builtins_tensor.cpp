#include "builtins_internal.h"

#include "tensor.h"
#include "value_ops.h"

#include <cmath>
#include <cstring>
#include <limits>

const char *tensor_builtin_name(int functype) {
    switch (functype) {
        case B_tensor_zeros: return "std.tensor.zeros";
        case B_tensor_full: return "std.tensor.full";
        case B_tensor_from_list: return "std.tensor.from_list";
        case B_tensor_copy: return "std.tensor.copy";
        case B_tensor_shape: return "std.tensor.shape";
        case B_tensor_rank: return "std.tensor.rank";
        case B_tensor_dtype: return "std.tensor.dtype";
        case B_tensor_strides: return "std.tensor.strides";
        case B_tensor_numel: return "std.tensor.numel";
        case B_tensor_is_contiguous: return "std.tensor.is_contiguous";
        case B_tensor_get: return "std.tensor.get";
        case B_tensor_set: return "std.tensor.set";
        case B_tensor_to_list: return "std.tensor.to_list";
        case B_tensor_slice: return "std.tensor.slice";
        case B_tensor_transpose: return "std.tensor.transpose";
        case B_tensor_reshape: return "std.tensor.reshape";
        case B_tensor_contiguous: return "std.tensor.contiguous";
        case B_tensor_astype: return "std.tensor.astype";
        case B_tensor_add: return "std.tensor.add";
        case B_tensor_sub: return "std.tensor.sub";
        case B_tensor_mul: return "std.tensor.mul";
        case B_tensor_div: return "std.tensor.div";
        case B_tensor_neg: return "std.tensor.neg";
        case B_tensor_scale: return "std.tensor.scale";
        case B_tensor_sum: return "std.tensor.sum";
        case B_tensor_mean: return "std.tensor.mean";
        case B_tensor_min: return "std.tensor.min";
        case B_tensor_max: return "std.tensor.max";
        case B_tensor_matmul: return "std.tensor.matmul";
        case B_tensor_equal: return "std.tensor.equal";
        case B_tensor_all_close: return "std.tensor.all_close";
        default: return "tensor function";
    }
}

namespace {

struct value_t *raise_tensor_error(const tensor_error &error) {
    if (g_interrupted)
        return NULL;
    eval_raise(newerrorval(error.failed() ? error.kind : "tensor.error",
                           error.failed() ? error.message
                                          : "tensor operation failed"));
    return NULL;
}

bool check_arity(int functype, std::size_t actual, std::size_t expected) {
    if (actual == expected)
        return true;
    yyerror("%s expects %d argument(s), got %d", tensor_builtin_name(functype),
            (int)expected, (int)actual);
    return false;
}

bool check_arity_range(int functype, std::size_t actual, std::size_t minimum,
                       std::size_t maximum) {
    if (actual >= minimum && actual <= maximum)
        return true;
    yyerror("%s expects %d to %d arguments, got %d",
            tensor_builtin_name(functype), (int)minimum, (int)maximum,
            (int)actual);
    return false;
}

struct tensor_value_t *require_tensor(int functype, struct value_t *value) {
    if (value && value->type == T_tensor)
        return (struct tensor_value_t *)value;
    yyerror("%s expects a tensor, got %s", tensor_builtin_name(functype),
            typename_of(value));
    return NULL;
}

const tensor_storage_ptr &tensor_storage_of(struct tensor_value_t *value) {
    static const tensor_storage_ptr empty;
    return value ? value->value.read() : empty;
}

bool shape_arg(struct value_t *value, std::vector<std::size_t> &shape,
               tensor_error &error) {
    if (!value || value->type != T_list) {
        error.set("tensor.shape", "shape must be a list of non-negative ints");
        return false;
    }
    const auto &items = ((struct list_value_t *)value)->payload->items;
    if (items.size() > 8) {
        error.set("tensor.rank", "tensor rank exceeds 8");
        return false;
    }
    shape.clear();
    shape.reserve(items.size());
    for (struct value_t *item : items) {
        if (!item || item->type != T_int ||
            ((struct int_value_t *)item)->value < 0) {
            error.set("tensor.shape",
                      "shape entries must be non-negative integers");
            return false;
        }
        shape.push_back(
            (std::size_t)((struct int_value_t *)item)->value);
    }
    return true;
}

bool nonnegative_int_arg(struct value_t *value, const char *what,
                         std::size_t &out, tensor_error &error) {
    if (!value || value->type != T_int ||
        ((struct int_value_t *)value)->value < 0) {
        error.set("tensor.index",
                  std::string(what) + " must be a non-negative integer");
        return false;
    }
    out = (std::size_t)((struct int_value_t *)value)->value;
    return true;
}

bool dtype_arg(struct value_t *value, tensor_dtype &dtype,
               tensor_error &error) {
    if (!value || value->type != T_string) {
        error.set("tensor.dtype_mismatch", "dtype must be a string");
        return false;
    }
    const char *name = ((struct string_value_t *)value)->value;
    if (!tensor_dtype_parse(name, &dtype)) {
        error.set("tensor.unsupported_dtype",
                  std::string("unsupported tensor dtype: ") +
                      (name ? name : ""));
        return false;
    }
    return true;
}

bool flatten_list(struct value_t *value, std::size_t depth,
                  std::vector<std::size_t> &shape,
                  std::vector<struct value_t *> &values,
                  tensor_error &error) {
    if (value && value->type == T_list) {
        if (depth >= 8) {
            error.set("tensor.rank", "tensor rank exceeds 8");
            return false;
        }
        const auto &items = ((struct list_value_t *)value)->payload->items;
        if (depth == shape.size()) {
            shape.push_back(items.size());
        } else if (shape[depth] != items.size()) {
            error.set("tensor.shape_mismatch",
                      "from_list requires a rectangular nested list");
            return false;
        }
        for (struct value_t *item : items) {
            if (!flatten_list(item, depth + 1, shape, values, error))
                return false;
        }
        return true;
    }
    if (depth != shape.size()) {
        error.set("tensor.shape_mismatch",
                  "from_list requires a rectangular nested list");
        return false;
    }
    if (!is_numeric(value)) {
        error.set("tensor.dtype_mismatch",
                  "from_list values must be numbers");
        return false;
    }
    values.push_back(value);
    return true;
}

bool write_element(tensor_storage &storage, std::size_t index,
                   struct value_t *value, tensor_error &error) {
    if (value && value->type == T_int)
        return tensor_write_int64(
            storage, index, (std::int64_t)((struct int_value_t *)value)->value,
            &error);
    return tensor_write_double(storage, index, as_double(value), &error);
}

struct value_t *number_at(const tensor_storage &storage, std::size_t index) {
    std::size_t offset = 0;
    if (!storage.flat_byte_offset(index, &offset))
        return newfloatval(0.0);
    const unsigned char *p = storage.bytes() + offset;
    switch (storage.dtype) {
        case TENSOR_F32: {
            float value = 0.0f;
            std::memcpy(&value, p, sizeof(value));
            return newfloatval((double)value);
        }
        case TENSOR_F64: {
            double value = 0.0;
            std::memcpy(&value, p, sizeof(value));
            return newfloatval(value);
        }
        case TENSOR_I32: {
            std::int32_t value = 0;
            std::memcpy(&value, p, sizeof(value));
            return newintval((long long)value);
        }
        case TENSOR_I64: {
            std::int64_t value = 0;
            std::memcpy(&value, p, sizeof(value));
            return newintval((long long)value);
        }
    }
    return newfloatval(0.0);
}

struct value_t *tensor_from_storage(const tensor_storage_ptr &storage,
                                    tensor_error &error) {
    if (!storage)
        return raise_tensor_error(error);
    return newtensorval(storage);
}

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

bool optional_dtype(const std::vector<struct value_t *> &args,
                    std::size_t index, tensor_dtype &dtype,
                    tensor_error &error) {
    if (args.size() <= index)
        return true;
    return dtype_arg(args[index], dtype, error);
}

} // namespace

struct value_t *call_tensor_builtin(
    int functype, const std::vector<struct value_t *> &args) {
    tensor_error error;
    switch (functype) {
        case B_tensor_zeros: {
            if (!check_arity_range(functype, args.size(), 1, 2))
                return NULL;
            std::vector<std::size_t> shape;
            if (!shape_arg(args[0], shape, error))
                return raise_tensor_error(error);
            tensor_dtype dtype = TENSOR_F64;
            if (!optional_dtype(args, 1, dtype, error))
                return raise_tensor_error(error);
            return tensor_from_storage(
                tensor_new_storage(dtype, shape, &error), error);
        }
        case B_tensor_full: {
            if (!check_arity_range(functype, args.size(), 2, 3))
                return NULL;
            std::vector<std::size_t> shape;
            if (!shape_arg(args[0], shape, error))
                return raise_tensor_error(error);
            if (!is_numeric(args[1])) {
                yyerror("%s expects a numeric fill value, got %s",
                        tensor_builtin_name(functype), typename_of(args[1]));
                return NULL;
            }
            tensor_dtype dtype = TENSOR_F64;
            if (!optional_dtype(args, 2, dtype, error))
                return raise_tensor_error(error);
            tensor_storage_ptr storage =
                tensor_new_storage(dtype, shape, &error);
            if (!storage)
                return raise_tensor_error(error);
            for (std::size_t i = 0; i < storage->count(); ++i) {
                if (!write_element(*storage, i, args[1], error))
                    return raise_tensor_error(error);
            }
            return newtensorval(std::move(storage));
        }
        case B_tensor_from_list: {
            if (!check_arity_range(functype, args.size(), 1, 2))
                return NULL;
            if (!args[0] || args[0]->type != T_list) {
                yyerror("%s expects a list, got %s",
                        tensor_builtin_name(functype), typename_of(args[0]));
                return NULL;
            }
            tensor_dtype dtype = TENSOR_F64;
            if (!optional_dtype(args, 1, dtype, error))
                return raise_tensor_error(error);
            std::vector<std::size_t> shape;
            std::vector<struct value_t *> values;
            if (!flatten_list(args[0], 0, shape, values, error))
                return raise_tensor_error(error);
            tensor_storage_ptr storage =
                tensor_new_storage(dtype, shape, &error);
            if (!storage)
                return raise_tensor_error(error);
            for (std::size_t i = 0; i < values.size(); ++i) {
                if (!write_element(*storage, i, values[i], error))
                    return raise_tensor_error(error);
            }
            return newtensorval(std::move(storage));
        }
        case B_tensor_copy: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            return newtensorval(tensor_storage_of(value));
        }
        case B_tensor_shape: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            struct list_value_t *out = newlistval();
            for (std::size_t dim : storage->shape) {
                if (dim > (std::size_t)std::numeric_limits<long long>::max()) {
                    error.set("tensor.overflow", "shape dimension is too large");
                    freeval((struct value_t *)out);
                    return raise_tensor_error(error);
                }
                out->payload->items.push_back(newintval((long long)dim));
            }
            return (struct value_t *)out;
        }
        case B_tensor_rank: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            return newintval(storage ? (long long)storage->rank() : 0);
        }
        case B_tensor_dtype: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return newstrval("f64");
            return newstrval(tensor_dtype_name(storage->dtype));
        }
        case B_tensor_strides: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            struct list_value_t *out = newlistval();
            for (std::size_t stride : storage->strides) {
                if (stride >
                    (std::size_t)std::numeric_limits<long long>::max()) {
                    error.set("tensor.overflow", "stride is too large");
                    freeval((struct value_t *)out);
                    return raise_tensor_error(error);
                }
                out->payload->items.push_back(newintval((long long)stride));
            }
            return (struct value_t *)out;
        }
        case B_tensor_numel: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            const std::size_t count = storage ? storage->count() : 0;
            if (count > (std::size_t)std::numeric_limits<long long>::max()) {
                error.set("tensor.overflow", "tensor element count is too large");
                return raise_tensor_error(error);
            }
            return newintval((long long)count);
        }
        case B_tensor_is_contiguous: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            return newboolval(storage && storage->is_contiguous());
        }
        case B_tensor_get: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            if (!args[1] || args[1]->type != T_int ||
                ((struct int_value_t *)args[1])->value < 0) {
                error.set("tensor.index",
                          "tensor index must be a non-negative integer");
                return raise_tensor_error(error);
            }
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            const unsigned long long index =
                (unsigned long long)((struct int_value_t *)args[1])->value;
            if (index >= storage->count()) {
                error.set("tensor.index", "tensor index out of range");
                return raise_tensor_error(error);
            }
            return number_at(*storage, (std::size_t)index);
        }
        case B_tensor_set: {
            if (!check_arity(functype, args.size(), 3))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            if (!args[1] || args[1]->type != T_int ||
                ((struct int_value_t *)args[1])->value < 0) {
                error.set("tensor.index",
                          "tensor index must be a non-negative integer");
                return raise_tensor_error(error);
            }
            if (!is_numeric(args[2])) {
                yyerror("%s expects a numeric value, got %s",
                        tensor_builtin_name(functype), typename_of(args[2]));
                return NULL;
            }
            const tensor_storage_ptr &source = tensor_storage_of(value);
            if (!source)
                return raise_tensor_error(error);
            const unsigned long long index =
                (unsigned long long)((struct int_value_t *)args[1])->value;
            if (index >= source->count()) {
                error.set("tensor.index", "tensor index out of range");
                return raise_tensor_error(error);
            }
            tensor_storage_ptr storage =
                tensor_contiguous_copy(source, &error);
            if (!storage)
                return raise_tensor_error(error);
            if (!write_element(*storage, (std::size_t)index, args[2], error))
                return raise_tensor_error(error);
            return newtensorval(std::move(storage));
        }
        case B_tensor_to_list: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            struct list_value_t *out = newlistval();
            for (std::size_t i = 0; i < storage->count(); ++i)
                out->payload->items.push_back(number_at(*storage, i));
            return (struct value_t *)out;
        }
        case B_tensor_slice: {
            if (!check_arity(functype, args.size(), 4))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            std::size_t dim = 0;
            std::size_t start = 0;
            std::size_t stop = 0;
            if (!nonnegative_int_arg(args[1], "slice dimension", dim, error) ||
                !nonnegative_int_arg(args[2], "slice start", start, error) ||
                !nonnegative_int_arg(args[3], "slice stop", stop, error))
                return raise_tensor_error(error);
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            return tensor_from_storage(
                tensor_slice_view(storage, dim, start, stop, &error), error);
        }
        case B_tensor_transpose: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            return tensor_from_storage(tensor_transpose_view(storage, &error),
                                       error);
        }
        case B_tensor_reshape: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            std::vector<std::size_t> shape;
            if (!shape_arg(args[1], shape, error))
                return raise_tensor_error(error);
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            return tensor_from_storage(
                tensor_reshape_view(storage, shape, &error), error);
        }
        case B_tensor_contiguous: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            if (storage->is_contiguous())
                return newtensorval(storage);
            return tensor_from_storage(
                tensor_contiguous_copy(storage, &error), error);
        }
        case B_tensor_astype: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            tensor_dtype dtype = TENSOR_F64;
            if (!dtype_arg(args[1], dtype, error))
                return raise_tensor_error(error);
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            return tensor_from_storage(
                tensor_astype_copy(storage, dtype, &error), error);
        }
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
