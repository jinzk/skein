#include "builtins_tensor_internal.h"

using namespace tensor_builtin;

namespace {

bool shape_arg(struct value_t *value, std::vector<std::size_t> &shape,
               tensor_error &error) {
    if (!value || value->type != T_list) {
        error.set("tensor.shape", "shape must be a list of non-negative ints");
        return false;
    }
    const auto &items = ((struct list_value_t *)value)->payload->items;
    if (items.size() > kMaxTensorRank) {
        error.set("tensor.rank",
                  "tensor rank exceeds " +
                      std::to_string(kMaxTensorRank));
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
    return tensor_dtype_enum_arg(value, dtype, error);
}

bool flatten_list(struct value_t *value, std::size_t depth,
                  std::vector<std::size_t> &shape,
                  std::vector<struct value_t *> &values,
                  tensor_error &error) {
    if (value && value->type == T_list) {
        if (depth >= kMaxTensorRank) {
            error.set("tensor.rank",
                      "tensor rank exceeds " +
                          std::to_string(kMaxTensorRank));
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
        case TENSOR_I8: {
            std::int8_t value = 0;
            std::memcpy(&value, p, sizeof(value));
            return newintval((long long)value);
        }
        case TENSOR_I16: {
            std::int16_t value = 0;
            std::memcpy(&value, p, sizeof(value));
            return newintval((long long)value);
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
        case TENSOR_C64: {
            float pair[2] = {0.0f, 0.0f};
            std::memcpy(pair, p, sizeof(pair));
            return newfloatval((double)pair[0]);
        }
        case TENSOR_C128: {
            double pair[2] = {0.0, 0.0};
            std::memcpy(pair, p, sizeof(pair));
            return newfloatval(pair[0]);
        }
        case TENSOR_F16:
        case TENSOR_BF16:
            return newfloatval(tensor_read_double(storage, index));
    }
    return newfloatval(0.0);
}

struct value_t *tensor_from_storage(const tensor_storage_ptr &storage,
                                    tensor_error &error) {
    if (!storage)
        return raise_tensor_error(error);
    return newtensorval(storage);
}

bool optional_dtype(const std::vector<struct value_t *> &args,
                    std::size_t index, tensor_dtype &dtype,
                    tensor_error &error) {
    if (args.size() <= index)
        return true;
    return dtype_arg(args[index], dtype, error);
}

} // namespace

struct value_t *call_tensor_storage_builtin(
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
                return new_tensor_dtype_value(TENSOR_F64);
            return new_tensor_dtype_value(storage->dtype);
        }
        case B_tensor_dtype_name: {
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
        case B_tensor_dtype_from_string: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            if (!args[0] || args[0]->type != T_string) {
                yyerror("%s expects a string, got %s",
                        tensor_builtin_name(functype), typename_of(args[0]));
                return NULL;
            }
            struct value_t *result = new_tensor_dtype_from_string(
                ((struct string_value_t *)args[0])->value);
            if (!result)
                yyerror("unsupported tensor dtype: %s",
                        ((struct string_value_t *)args[0])->value);
            return result;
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
            if (tensor_dtype_is_complex(storage->dtype)) {
                error.set("tensor.unsupported_dtype",
                          "tensor.get cannot return a complex scalar; use get_pair");
                return raise_tensor_error(error);
            }
            const unsigned long long index =
                (unsigned long long)((struct int_value_t *)args[1])->value;
            if (index >= storage->count()) {
                error.set("tensor.index", "tensor index out of range");
                return raise_tensor_error(error);
            }
            return number_at(*storage, (std::size_t)index);
        }
        case B_tensor_get_pair: {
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
            double re = 0.0;
            double im = 0.0;
            if (!tensor_read_pair(*storage, (std::size_t)index, &re, &im)) {
                error.set("tensor.index", "invalid tensor element index");
                return raise_tensor_error(error);
            }
            struct list_value_t *pair = newtupleval();
            pair->payload->items.push_back(newfloatval(re));
            pair->payload->items.push_back(newfloatval(im));
            return (struct value_t *)pair;
        }
        case B_tensor_set_pair: {
            if (!check_arity(functype, args.size(), 4))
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
            if (!is_numeric(args[2]) || !is_numeric(args[3])) {
                yyerror("%s expects numeric real and imaginary components",
                        tensor_builtin_name(functype));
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
            if (!tensor_write_pair(*storage, (std::size_t)index,
                                   as_double(args[2]), as_double(args[3]),
                                   &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(storage));
        }
        case B_tensor_real:
        case B_tensor_imag: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            tensor_storage_ptr result;
            bool ok = functype == B_tensor_real
                          ? tensor_real_part(storage, &result, &error)
                          : tensor_imag_part(storage, &result, &error);
            if (!ok)
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_conj: {
            if (!check_arity(functype, args.size(), 1))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            const tensor_storage_ptr &storage = tensor_storage_of(value);
            if (!storage)
                return raise_tensor_error(error);
            tensor_storage_ptr result;
            if (!tensor_conj(storage, &result, &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_from_parts: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            struct tensor_value_t *real_value =
                require_tensor(functype, args[0]);
            struct tensor_value_t *imag_value =
                require_tensor(functype, args[1]);
            if (!real_value || !imag_value)
                return NULL;
            const tensor_storage_ptr &real = tensor_storage_of(real_value);
            const tensor_storage_ptr &imag = tensor_storage_of(imag_value);
            tensor_storage_ptr result;
            if (!tensor_from_parts(real, imag, &result, &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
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
            if (tensor_dtype_is_complex(source->dtype)) {
                error.set("tensor.unsupported_dtype",
                          "tensor.set cannot write a complex scalar; use set_pair");
                return raise_tensor_error(error);
            }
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
        case B_tensor_bmm: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            struct tensor_value_t *left = require_tensor(functype, args[0]);
            struct tensor_value_t *right = require_tensor(functype, args[1]);
            if (!left || !right)
                return NULL;
            tensor_storage_ptr result;
            if (!tensor_bmm(tensor_storage_of(left), tensor_storage_of(right),
                            &result, &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_broadcast_to: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            std::vector<std::size_t> shape;
            if (!shape_arg(args[1], shape, error))
                return raise_tensor_error(error);
            tensor_storage_ptr result;
            if (!tensor_broadcast_to(tensor_storage_of(value), shape, &result,
                                     &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_concat: {
            if (!check_arity(functype, args.size(), 2))
                return NULL;
            if (!args[0] || args[0]->type != T_list) {
                yyerror("%s expects a list of tensors",
                        tensor_builtin_name(functype));
                return NULL;
            }
            std::size_t dim = 0;
            if (!nonnegative_int_arg(args[1], "concat dimension", dim, error))
                return raise_tensor_error(error);
            std::vector<tensor_storage_ptr> inputs;
            for (struct value_t *item :
                 ((struct list_value_t *)args[0])->payload->items) {
                struct tensor_value_t *tensor =
                    require_tensor(functype, item);
                if (!tensor)
                    return NULL;
                inputs.push_back(tensor_storage_of(tensor));
            }
            tensor_storage_ptr result;
            if (!tensor_concat(inputs, dim, &result, &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_split: {
            if (!check_arity(functype, args.size(), 3))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            std::size_t dim = 0;
            std::size_t parts = 0;
            if (!nonnegative_int_arg(args[1], "split dimension", dim, error) ||
                !nonnegative_int_arg(args[2], "split parts", parts, error))
                return raise_tensor_error(error);
            std::vector<tensor_storage_ptr> pieces;
            if (!tensor_split(tensor_storage_of(value), dim, parts, &pieces,
                              &error))
                return raise_tensor_error(error);
            struct list_value_t *out = newlistval();
            for (auto &piece : pieces)
                out->payload->items.push_back(newtensorval(std::move(piece)));
            return (struct value_t *)out;
        }
        case B_tensor_gather: {
            if (!check_arity(functype, args.size(), 3))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            struct tensor_value_t *indices = require_tensor(functype, args[1]);
            if (!value || !indices)
                return NULL;
            std::size_t dim = 0;
            if (!nonnegative_int_arg(args[2], "gather dimension", dim, error))
                return raise_tensor_error(error);
            tensor_storage_ptr result;
            if (!tensor_index_select(tensor_storage_of(value),
                                     tensor_storage_of(indices), dim, &result,
                                     &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_quantize_symmetric: {
            if (!check_arity_range(functype, args.size(), 1, 2))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            std::size_t bits = 8;
            if (args.size() == 2 &&
                !nonnegative_int_arg(args[1], "quantize bits", bits, error))
                return raise_tensor_error(error);
            tensor_storage_ptr values;
            tensor_storage_ptr scale;
            if (!tensor_quantize_symmetric(
                    tensor_storage_of(value), (int)bits, &values, &scale,
                    &error))
                return raise_tensor_error(error);
            struct list_value_t *out = newlistval();
            out->payload->items.push_back(newtensorval(std::move(values)));
            out->payload->items.push_back(newtensorval(std::move(scale)));
            return (struct value_t *)out;
        }
        case B_tensor_quantize_symmetric_axis: {
            if (!check_arity_range(functype, args.size(), 2, 3))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            std::size_t dim = 0;
            if (!nonnegative_int_arg(args[1], "quantize axis", dim, error))
                return raise_tensor_error(error);
            std::size_t bits = 8;
            if (args.size() == 3 &&
                !nonnegative_int_arg(args[2], "quantize bits", bits, error))
                return raise_tensor_error(error);
            tensor_storage_ptr values;
            tensor_storage_ptr scale;
            if (!tensor_quantize_symmetric_axis(
                    tensor_storage_of(value), dim, (int)bits, &values, &scale,
                    &error))
                return raise_tensor_error(error);
            struct list_value_t *out = newlistval();
            out->payload->items.push_back(newtensorval(std::move(values)));
            out->payload->items.push_back(newtensorval(std::move(scale)));
            return (struct value_t *)out;
        }
        case B_tensor_dequantize_symmetric: {
            if (!check_arity_range(functype, args.size(), 3, 4))
                return NULL;
            struct tensor_value_t *values = require_tensor(functype, args[0]);
            struct tensor_value_t *scale = require_tensor(functype, args[1]);
            if (!values || !scale)
                return NULL;
            std::size_t dim = 0;
            if (!nonnegative_int_arg(args[2], "dequantize axis", dim, error))
                return raise_tensor_error(error);
            tensor_dtype dtype = TENSOR_F64;
            if (args.size() == 4 && !dtype_arg(args[3], dtype, error))
                return raise_tensor_error(error);
            tensor_storage_ptr result;
            if (!tensor_dequantize_symmetric(
                    tensor_storage_of(values), tensor_storage_of(scale),
                    (int)dim, dtype, &result, &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_unfold2d: {
            if (!check_arity_range(functype, args.size(), 3, 7))
                return NULL;
            struct tensor_value_t *value = require_tensor(functype, args[0]);
            if (!value)
                return NULL;
            std::size_t kernel_h = 0;
            std::size_t kernel_w = 0;
            std::size_t stride_h = 1;
            std::size_t stride_w = 1;
            std::size_t padding = 0;
            std::size_t dilation = 1;
            if (!nonnegative_int_arg(args[1], "unfold2d kernel_h", kernel_h,
                                     error) ||
                !nonnegative_int_arg(args[2], "unfold2d kernel_w", kernel_w,
                                     error))
                return raise_tensor_error(error);
            if (args.size() >= 4 &&
                !nonnegative_int_arg(args[3], "unfold2d stride_h", stride_h,
                                     error))
                return raise_tensor_error(error);
            if (args.size() >= 5 &&
                !nonnegative_int_arg(args[4], "unfold2d stride_w", stride_w,
                                     error))
                return raise_tensor_error(error);
            if (args.size() >= 6 &&
                !nonnegative_int_arg(args[5], "unfold2d padding", padding,
                                     error))
                return raise_tensor_error(error);
            if (args.size() >= 7 &&
                !nonnegative_int_arg(args[6], "unfold2d dilation", dilation,
                                     error))
                return raise_tensor_error(error);
            tensor_storage_ptr result;
            if (!tensor_unfold2d(tensor_storage_of(value), kernel_h,
                                 kernel_w, stride_h, stride_w, padding,
                                 dilation, &result, &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
        }
        case B_tensor_matmul_i8_scaled: {
            if (!check_arity_range(functype, args.size(), 4, 6))
                return NULL;
            struct tensor_value_t *left = require_tensor(functype, args[0]);
            struct tensor_value_t *right = require_tensor(functype, args[1]);
            struct tensor_value_t *scale = require_tensor(functype, args[2]);
            if (!left || !right || !scale)
                return NULL;
            std::size_t dim = 0;
            if (!nonnegative_int_arg(args[3], "matmul_i8_scaled axis", dim,
                                     error))
                return raise_tensor_error(error);
            tensor_storage_ptr bias;
            if (args.size() >= 5 && args[4] && args[4]->type != T_null) {
                struct tensor_value_t *bias_value =
                    require_tensor(functype, args[4]);
                if (!bias_value)
                    return NULL;
                bias = tensor_storage_of(bias_value);
            }
            tensor_dtype dtype = TENSOR_F64;
            if (args.size() == 6 && !dtype_arg(args[5], dtype, error))
                return raise_tensor_error(error);
            tensor_storage_ptr result;
            if (!tensor_matmul_i8_scaled(
                    tensor_storage_of(left), tensor_storage_of(right),
                    tensor_storage_of(scale), (int)dim, bias, dtype, &result,
                    &error))
                return raise_tensor_error(error);
            return newtensorval(std::move(result));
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
            if (tensor_dtype_is_complex(storage->dtype)) {
                for (std::size_t i = 0; i < storage->count(); ++i) {
                    double re = 0.0;
                    double im = 0.0;
                    if (!tensor_read_pair(*storage, i, &re, &im)) {
                        error.set("tensor.index",
                                  "invalid tensor element index");
                        freeval((struct value_t *)out);
                        return raise_tensor_error(error);
                    }
                    struct list_value_t *pair = newtupleval();
                    pair->payload->items.push_back(newfloatval(re));
                    pair->payload->items.push_back(newfloatval(im));
                    out->payload->items.push_back((struct value_t *)pair);
                }
            } else {
                for (std::size_t i = 0; i < storage->count(); ++i)
                    out->payload->items.push_back(number_at(*storage, i));
            }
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
        default:
            yyerror("unknown built-in function %d", functype);
            return NULL;
    }
}
