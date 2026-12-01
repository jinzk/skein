#include "tensor.h"
#include "tensor_simd.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace {

constexpr std::size_t kMaxTensorRank = 8;

bool mul_overflow(std::size_t a, std::size_t b, std::size_t *out) {
    if (a != 0 && b > std::numeric_limits<std::size_t>::max() / a)
        return true;
    if (out)
        *out = a * b;
    return false;
}

bool add_overflow(std::size_t a, std::size_t b, std::size_t *out) {
    if (a > std::numeric_limits<std::size_t>::max() - b)
        return true;
    if (out)
        *out = a + b;
    return false;
}

void fail(tensor_error *error, const char *kind, const std::string &message) {
    if (error)
        error->set(kind, message);
}

bool is_integer_dtype(tensor_dtype dtype) {
    return dtype == TENSOR_I32 || dtype == TENSOR_I64;
}

bool checked_add_i64(std::int64_t a, std::int64_t b, std::int64_t *out) {
#if defined(__GNUC__) || defined(__clang__)
    return !__builtin_add_overflow(a, b, out);
#else
    if ((b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) ||
        (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b))
        return false;
    *out = a + b;
    return true;
#endif
}

bool checked_sub_i64(std::int64_t a, std::int64_t b, std::int64_t *out) {
#if defined(__GNUC__) || defined(__clang__)
    return !__builtin_sub_overflow(a, b, out);
#else
    if ((b < 0 && a > std::numeric_limits<std::int64_t>::max() + b) ||
        (b > 0 && a < std::numeric_limits<std::int64_t>::min() + b))
        return false;
    *out = a - b;
    return true;
#endif
}

bool checked_mul_i64(std::int64_t a, std::int64_t b, std::int64_t *out) {
#if defined(__GNUC__) || defined(__clang__)
    return !__builtin_mul_overflow(a, b, out);
#else
    if (a == 0 || b == 0) {
        *out = 0;
        return true;
    }
    if (a == -1) {
        if (b == std::numeric_limits<std::int64_t>::min())
            return false;
        *out = -b;
        return true;
    }
    if (b == -1) {
        if (a == std::numeric_limits<std::int64_t>::min())
            return false;
        *out = -a;
        return true;
    }
    if (a > 0) {
        if (b > 0) {
            if (a > std::numeric_limits<std::int64_t>::max() / b)
                return false;
        } else if (b < std::numeric_limits<std::int64_t>::min() / a) {
            return false;
        }
    } else {
        if (b > 0) {
            if (a < std::numeric_limits<std::int64_t>::min() / b)
                return false;
        } else if (a != 0 &&
                   b < std::numeric_limits<std::int64_t>::max() / a) {
            return false;
        }
    }
    *out = a * b;
    return true;
#endif
}

bool read_integer(const tensor_storage &storage, std::size_t flat,
                  std::int64_t *out) {
    std::size_t offset = 0;
    if (!storage.flat_byte_offset(flat, &offset))
        return false;
    const unsigned char *p = storage.bytes() + offset;
    if (storage.dtype == TENSOR_I32) {
        std::int32_t value = 0;
        std::memcpy(&value, p, sizeof(value));
        *out = value;
        return true;
    }
    if (storage.dtype == TENSOR_I64) {
        std::memcpy(out, p, sizeof(*out));
        return true;
    }
    return false;
}

void scalar_binary_f32(const float *a, const float *b, float *out,
                       std::size_t count, tensor_binary_kind op) {
    switch (op) {
        case TENSOR_ADD:
            for (std::size_t i = 0; i < count; ++i)
                out[i] = a[i] + b[i];
            break;
        case TENSOR_SUB:
            for (std::size_t i = 0; i < count; ++i)
                out[i] = a[i] - b[i];
            break;
        case TENSOR_MUL:
            for (std::size_t i = 0; i < count; ++i)
                out[i] = a[i] * b[i];
            break;
        case TENSOR_DIV:
            for (std::size_t i = 0; i < count; ++i)
                out[i] = a[i] / b[i];
            break;
    }
}

void scalar_binary_f64(const double *a, const double *b, double *out,
                       std::size_t count, tensor_binary_kind op) {
    switch (op) {
        case TENSOR_ADD:
            for (std::size_t i = 0; i < count; ++i)
                out[i] = a[i] + b[i];
            break;
        case TENSOR_SUB:
            for (std::size_t i = 0; i < count; ++i)
                out[i] = a[i] - b[i];
            break;
        case TENSOR_MUL:
            for (std::size_t i = 0; i < count; ++i)
                out[i] = a[i] * b[i];
            break;
        case TENSOR_DIV:
            for (std::size_t i = 0; i < count; ++i)
                out[i] = a[i] / b[i];
            break;
    }
}

void scalar_scale_f32(const float *a, float factor, float *out,
                      std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] * factor;
}

void scalar_scale_f64(const double *a, double factor, double *out,
                      std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] * factor;
}

void scalar_matmul_f32(const float *a, const float *b, float *out,
                       std::size_t m, std::size_t k, std::size_t n) {
    std::vector<double> row(n, 0.0);
    for (std::size_t i = 0; i < m; ++i) {
        std::fill(row.begin(), row.end(), 0.0);
        for (std::size_t p = 0; p < k; ++p) {
            const double factor = (double)a[i * k + p];
            for (std::size_t j = 0; j < n; ++j)
                row[j] += factor * (double)b[p * n + j];
        }
        for (std::size_t j = 0; j < n; ++j)
            out[i * n + j] = (float)row[j];
    }
}

void scalar_matmul_f64(const double *a, const double *b, double *out,
                       std::size_t m, std::size_t k, std::size_t n) {
    std::vector<double> row(n, 0.0);
    for (std::size_t i = 0; i < m; ++i) {
        std::fill(row.begin(), row.end(), 0.0);
        for (std::size_t p = 0; p < k; ++p) {
            const double factor = a[i * k + p];
            for (std::size_t j = 0; j < n; ++j)
                row[j] += factor * b[p * n + j];
        }
        std::copy(row.begin(), row.end(), out + i * n);
    }
}

} // namespace

const char *tensor_dtype_name(tensor_dtype dtype) {
    switch (dtype) {
        case TENSOR_F32: return "f32";
        case TENSOR_F64: return "f64";
        case TENSOR_I32: return "i32";
        case TENSOR_I64: return "i64";
    }
    return "unknown";
}

bool tensor_dtype_parse(const char *name, tensor_dtype *out) {
    if (!name)
        return false;
    if (std::strcmp(name, "f32") == 0) {
        if (out) *out = TENSOR_F32;
        return true;
    }
    if (std::strcmp(name, "f64") == 0) {
        if (out) *out = TENSOR_F64;
        return true;
    }
    if (std::strcmp(name, "i32") == 0) {
        if (out) *out = TENSOR_I32;
        return true;
    }
    if (std::strcmp(name, "i64") == 0) {
        if (out) *out = TENSOR_I64;
        return true;
    }
    return false;
}

std::size_t tensor_dtype_size(tensor_dtype dtype) {
    switch (dtype) {
        case TENSOR_F32:
        case TENSOR_I32:
            return 4;
        case TENSOR_F64:
        case TENSOR_I64:
            return 8;
    }
    return 0;
}

bool tensor_numel(const std::vector<std::size_t> &shape, std::size_t *out,
                  tensor_error *error) {
    if (shape.size() > kMaxTensorRank) {
        fail(error, "tensor.rank", "tensor rank exceeds 8");
        return false;
    }
    std::size_t count = 1;
    for (std::size_t dim : shape) {
        if (mul_overflow(count, dim, &count)) {
            fail(error, "tensor.shape", "shape product overflows address space");
            return false;
        }
    }
    if (out)
        *out = count;
    return true;
}

bool tensor_strides(const std::vector<std::size_t> &shape, tensor_dtype dtype,
                    std::vector<std::size_t> *out, tensor_error *error) {
    std::size_t count = 0;
    if (!tensor_numel(shape, &count, error))
        return false;
    const std::size_t itemsize = tensor_dtype_size(dtype);
    if (itemsize == 0) {
        fail(error, "tensor.unsupported_dtype", "unsupported tensor dtype");
        return false;
    }
    if (mul_overflow(count, itemsize, nullptr)) {
        fail(error, "tensor.shape", "tensor byte size overflows address space");
        return false;
    }

    std::vector<std::size_t> result(shape.size(), 1);
    std::size_t stride = 1;
    for (std::size_t i = shape.size(); i-- > 0;) {
        result[i] = stride;
        if (i > 0) {
            if (shape[i] == 0) {
                stride = 0;
            } else if (mul_overflow(stride, shape[i], &stride)) {
                fail(error, "tensor.shape",
                     "tensor stride overflows address space");
                return false;
            }
        }
    }
    if (out)
        *out = std::move(result);
    return true;
}

tensor_storage::tensor_storage(tensor_dtype dtype_,
                               std::vector<std::size_t> shape_)
    : dtype(dtype_), shape(std::move(shape_)), offset(0), nbytes(0) {
    tensor_error error;
    if (!tensor_strides(shape, dtype, &strides, &error)) {
        strides.assign(shape.size(), 0);
        return;
    }
    std::size_t count = 0;
    if (!tensor_numel(shape, &count, nullptr))
        return;
    if (mul_overflow(count, itemsize(), &nbytes))
        return;
    const std::size_t words = nbytes / 8 + (nbytes % 8 != 0 ? 1 : 0);
    data = std::make_shared<std::vector<std::uint64_t>>(words, 0);
}

tensor_storage::tensor_storage(tensor_dtype dtype_,
                               std::vector<std::size_t> shape_,
                               std::vector<std::size_t> strides_,
                               std::size_t offset_, std::size_t nbytes_,
                               std::shared_ptr<std::vector<std::uint64_t>> data_)
    : dtype(dtype_), shape(std::move(shape_)), strides(std::move(strides_)),
      offset(offset_), nbytes(nbytes_), data(std::move(data_)) {}

std::size_t tensor_storage::count() const {
    std::size_t result = 0;
    if (!tensor_numel(shape, &result, nullptr))
        return 0;
    return result;
}

bool tensor_storage::is_contiguous() const {
    if (rank() == 0)
        return true;
    std::vector<std::size_t> dense;
    tensor_error error;
    if (!tensor_strides(shape, dtype, &dense, &error))
        return false;
    return strides == dense;
}

const unsigned char *tensor_storage::bytes() const {
    return data ? reinterpret_cast<const unsigned char *>(data->data())
                : nullptr;
}

unsigned char *tensor_storage::bytes() {
    return data ? reinterpret_cast<unsigned char *>(data->data()) : nullptr;
}

bool tensor_storage::flat_byte_offset(std::size_t flat,
                                      std::size_t *out) const {
    if (flat >= count())
        return false;
    std::size_t byte_offset = offset;
    for (std::size_t i = shape.size(); i-- > 0;) {
        const std::size_t index = flat % shape[i];
        flat /= shape[i];
        std::size_t delta = 0;
        if (index != 0 &&
            (mul_overflow(index, strides[i], &delta) ||
             mul_overflow(delta, itemsize(), &delta) ||
             add_overflow(byte_offset, delta, &byte_offset)))
            return false;
    }
    if (out)
        *out = byte_offset;
    return true;
}

tensor_storage_ptr tensor_new_storage(tensor_dtype dtype,
                                      const std::vector<std::size_t> &shape,
                                      tensor_error *error) {
    if (!tensor_strides(shape, dtype, nullptr, error))
        return nullptr;
    return std::make_shared<tensor_storage>(dtype, shape);
}

tensor_storage_ptr tensor_make_view(
    const tensor_storage_ptr &base, std::vector<std::size_t> shape,
    std::vector<std::size_t> strides, std::size_t offset,
    tensor_error *error) {
    if (!base) {
        fail(error, "tensor.shape", "cannot make a view of an empty tensor");
        return nullptr;
    }
    if (shape.size() > kMaxTensorRank || strides.size() != shape.size()) {
        fail(error, "tensor.rank", "invalid view rank or stride length");
        return nullptr;
    }
    std::size_t count = 0;
    if (!tensor_numel(shape, &count, error))
        return nullptr;

    const std::size_t itemsize = tensor_dtype_size(base->dtype);
    std::size_t span = 0;
    for (std::size_t i = 0; i < shape.size(); ++i) {
        if (shape[i] == 0)
            continue;
        std::size_t delta = 0;
        if (mul_overflow(shape[i] - 1, strides[i], &delta) ||
            mul_overflow(delta, itemsize, &delta)) {
            fail(error, "tensor.shape", "view stride overflows address space");
            return nullptr;
        }
        if (add_overflow(span, delta, &span)) {
            fail(error, "tensor.shape", "view span overflows address space");
            return nullptr;
        }
    }
    std::size_t end = 0;
    if (add_overflow(offset, span, &end) ||
        (count != 0 && add_overflow(end, itemsize, &end)) ||
        end > base->nbytes) {
        fail(error, "tensor.index", "view extends beyond tensor storage");
        return nullptr;
    }

    return std::make_shared<tensor_storage>(
        base->dtype, std::move(shape), std::move(strides), offset, base->nbytes,
        base->data);
}

tensor_storage_ptr tensor_contiguous_copy(const tensor_storage_ptr &src,
                                          tensor_error *error) {
    if (!src) {
        fail(error, "tensor.shape", "cannot copy an empty tensor");
        return nullptr;
    }
    tensor_storage_ptr dst = tensor_new_storage(src->dtype, src->shape, error);
    if (!dst)
        return nullptr;
    const std::size_t itemsize = src->itemsize();
    const std::size_t count = src->count();
    for (std::size_t i = 0; i < count; ++i) {
        std::size_t from = 0;
        if (!src->flat_byte_offset(i, &from)) {
            fail(error, "tensor.index", "invalid tensor index during copy");
            return nullptr;
        }
        std::memcpy(dst->bytes() + i * itemsize, src->bytes() + from,
                    itemsize);
    }
    return dst;
}

tensor_storage_ptr tensor_astype_copy(const tensor_storage_ptr &src,
                                      tensor_dtype dtype,
                                      tensor_error *error) {
    if (!src) {
        fail(error, "tensor.shape", "cannot convert an empty tensor");
        return nullptr;
    }
    tensor_storage_ptr dst = tensor_new_storage(dtype, src->shape, error);
    if (!dst)
        return nullptr;
    const bool source_is_int =
        src->dtype == TENSOR_I32 || src->dtype == TENSOR_I64;
    const bool target_is_int =
        dst->dtype == TENSOR_I32 || dst->dtype == TENSOR_I64;
    const std::size_t count = src->count();
    for (std::size_t i = 0; i < count; ++i) {
        if (source_is_int) {
            std::size_t from = 0;
            if (!src->flat_byte_offset(i, &from)) {
                fail(error, "tensor.index",
                     "invalid tensor index during astype");
                return nullptr;
            }
            std::int64_t value = 0;
            if (src->dtype == TENSOR_I32) {
                std::int32_t narrow = 0;
                std::memcpy(&narrow, src->bytes() + from, sizeof(narrow));
                value = narrow;
            } else {
                std::memcpy(&value, src->bytes() + from, sizeof(value));
            }
            bool ok = target_is_int
                          ? tensor_write_int64(*dst, i, value, error)
                          : tensor_write_double(*dst, i, (double)value, error);
            if (!ok)
                return nullptr;
        } else {
            if (!tensor_write_double(*dst, i, tensor_read_double(*src, i),
                                     error))
                return nullptr;
        }
    }
    return dst;
}

tensor_storage_ptr tensor_slice_view(const tensor_storage_ptr &base,
                                     std::size_t dim, std::size_t start,
                                     std::size_t stop, tensor_error *error) {
    if (!base) {
        fail(error, "tensor.shape", "cannot slice an empty tensor");
        return nullptr;
    }
    if (dim >= base->rank()) {
        fail(error, "tensor.index", "slice dimension out of range");
        return nullptr;
    }
    if (start > stop || stop > base->shape[dim]) {
        fail(error, "tensor.index", "slice range is out of bounds");
        return nullptr;
    }
    std::vector<std::size_t> shape = base->shape;
    shape[dim] = stop - start;
    std::size_t offset = base->offset;
    if (start != 0) {
        std::size_t delta = 0;
        if (mul_overflow(start, base->strides[dim], &delta) ||
            mul_overflow(delta, base->itemsize(), &delta) ||
            add_overflow(offset, delta, &offset)) {
            fail(error, "tensor.shape", "slice offset overflows address space");
            return nullptr;
        }
    }
    return tensor_make_view(base, std::move(shape), base->strides, offset,
                            error);
}

tensor_storage_ptr tensor_transpose_view(const tensor_storage_ptr &base,
                                         tensor_error *error) {
    if (!base) {
        fail(error, "tensor.shape", "cannot transpose an empty tensor");
        return nullptr;
    }
    std::vector<std::size_t> shape = base->shape;
    std::vector<std::size_t> strides = base->strides;
    for (std::size_t left = 0, right = shape.empty() ? 0 : shape.size() - 1;
         left < right; ++left, --right) {
        std::swap(shape[left], shape[right]);
        std::swap(strides[left], strides[right]);
    }
    return tensor_make_view(base, std::move(shape), std::move(strides),
                            base->offset, error);
}

tensor_storage_ptr tensor_reshape_view(
    const tensor_storage_ptr &base, const std::vector<std::size_t> &shape,
    tensor_error *error) {
    if (!base) {
        fail(error, "tensor.shape", "cannot reshape an empty tensor");
        return nullptr;
    }
    std::size_t count = 0;
    if (!tensor_numel(shape, &count, error))
        return nullptr;
    if (count != base->count()) {
        fail(error, "tensor.shape_mismatch",
             "reshape must preserve the number of elements");
        return nullptr;
    }
    if (base->shape == shape)
        return tensor_make_view(base, shape, base->strides, base->offset,
                                error);
    if (base->is_contiguous()) {
        std::vector<std::size_t> strides;
        if (!tensor_strides(shape, base->dtype, &strides, error))
            return nullptr;
        return tensor_make_view(base, shape, std::move(strides), base->offset,
                                error);
    }
    /* A non-contiguous reshape is allowed only when it removes size-1 axes.
     * This preserves the element mapping and is what Matrix.col needs. */
    std::vector<std::size_t> squeezed_shape;
    std::vector<std::size_t> squeezed_strides;
    for (std::size_t i = 0; i < base->shape.size(); ++i) {
        if (base->shape[i] == 1)
            continue;
        squeezed_shape.push_back(base->shape[i]);
        squeezed_strides.push_back(base->strides[i]);
    }
    if (squeezed_shape != shape) {
        fail(error, "tensor.not_contiguous",
             "reshape requires a contiguous tensor or singleton-axis removal");
        return nullptr;
    }
    return tensor_make_view(base, shape, std::move(squeezed_strides),
                            base->offset, error);
}

bool tensor_binary_op(const tensor_storage_ptr &a, const tensor_storage_ptr &b,
                      tensor_binary_kind op, tensor_storage_ptr *out,
                      tensor_error *error) {
    if (!a || !b) {
        fail(error, "tensor.shape", "cannot operate on an empty tensor");
        return false;
    }
    if (a->dtype != b->dtype) {
        fail(error, "tensor.dtype_mismatch",
             "tensor operands must have the same dtype");
        return false;
    }
    if (a->shape != b->shape) {
        fail(error, "tensor.shape_mismatch",
             "tensor operands must have the same shape");
        return false;
    }
    if (op == TENSOR_DIV && is_integer_dtype(a->dtype)) {
        fail(error, "tensor.unsupported_dtype",
             "tensor.div requires f32 or f64");
        return false;
    }
    tensor_storage_ptr dst = tensor_new_storage(a->dtype, a->shape, error);
    if (!dst)
        return false;
    const std::size_t count = a->count();
    if (is_integer_dtype(a->dtype)) {
        for (std::size_t i = 0; i < count; ++i) {
            std::int64_t left = 0;
            std::int64_t right = 0;
            std::int64_t result = 0;
            if (!read_integer(*a, i, &left) ||
                !read_integer(*b, i, &right)) {
                fail(error, "tensor.index", "invalid tensor element index");
                return false;
            }
            bool ok = true;
            switch (op) {
                case TENSOR_ADD:
                    ok = checked_add_i64(left, right, &result);
                    break;
                case TENSOR_SUB:
                    ok = checked_sub_i64(left, right, &result);
                    break;
                case TENSOR_MUL:
                    ok = checked_mul_i64(left, right, &result);
                    break;
                case TENSOR_DIV:
                    ok = false;
                    break;
            }
            if (!ok) {
                fail(error, "tensor.overflow", "integer tensor overflow");
                return false;
            }
            if (!tensor_write_int64(*dst, i, result, error))
                return false;
        }
        *out = std::move(dst);
        return true;
    }

    if (a->is_contiguous() && b->is_contiguous()) {
        if (a->dtype == TENSOR_F32) {
            const float *left = reinterpret_cast<const float *>(
                a->bytes() + a->offset);
            const float *right = reinterpret_cast<const float *>(
                b->bytes() + b->offset);
            float *target = reinterpret_cast<float *>(dst->bytes());
            if (tensor_simd_avx2_enabled()) {
                switch (op) {
                    case TENSOR_ADD: tensor_simd_add_f32(left, right, target, count); break;
                    case TENSOR_SUB: tensor_simd_sub_f32(left, right, target, count); break;
                    case TENSOR_MUL: tensor_simd_mul_f32(left, right, target, count); break;
                    case TENSOR_DIV: tensor_simd_div_f32(left, right, target, count); break;
                }
            } else {
                scalar_binary_f32(left, right, target, count, op);
            }
        } else {
            const double *left = reinterpret_cast<const double *>(
                a->bytes() + a->offset);
            const double *right = reinterpret_cast<const double *>(
                b->bytes() + b->offset);
            double *target = reinterpret_cast<double *>(dst->bytes());
            if (tensor_simd_avx2_enabled()) {
                switch (op) {
                    case TENSOR_ADD: tensor_simd_add_f64(left, right, target, count); break;
                    case TENSOR_SUB: tensor_simd_sub_f64(left, right, target, count); break;
                    case TENSOR_MUL: tensor_simd_mul_f64(left, right, target, count); break;
                    case TENSOR_DIV: tensor_simd_div_f64(left, right, target, count); break;
                }
            } else {
                scalar_binary_f64(left, right, target, count, op);
            }
        }
        *out = std::move(dst);
        return true;
    }

    for (std::size_t i = 0; i < count; ++i) {
        double left = tensor_read_double(*a, i);
        double right = tensor_read_double(*b, i);
        if (a->dtype == TENSOR_F32) {
            float x = (float)left;
            float y = (float)right;
            float result = 0.0f;
            switch (op) {
                case TENSOR_ADD: result = x + y; break;
                case TENSOR_SUB: result = x - y; break;
                case TENSOR_MUL: result = x * y; break;
                case TENSOR_DIV: result = x / y; break;
            }
            if (!tensor_write_double(*dst, i, (double)result, error))
                return false;
        } else {
            double result = 0.0;
            switch (op) {
                case TENSOR_ADD: result = left + right; break;
                case TENSOR_SUB: result = left - right; break;
                case TENSOR_MUL: result = left * right; break;
                case TENSOR_DIV: result = left / right; break;
            }
            if (!tensor_write_double(*dst, i, result, error))
                return false;
        }
    }
    *out = std::move(dst);
    return true;
}

bool tensor_scale(const tensor_storage_ptr &a, double factor,
                  bool factor_is_int, std::int64_t int_factor,
                  tensor_storage_ptr *out, tensor_error *error) {
    if (!a) {
        fail(error, "tensor.shape", "cannot scale an empty tensor");
        return false;
    }
    tensor_storage_ptr dst = tensor_new_storage(a->dtype, a->shape, error);
    if (!dst)
        return false;
    const std::size_t count = a->count();
    if (is_integer_dtype(a->dtype)) {
        if (!factor_is_int) {
            fail(error, "tensor.dtype_mismatch",
                 "integer tensor scale requires an integer factor");
            return false;
        }
        for (std::size_t i = 0; i < count; ++i) {
            std::int64_t value = 0;
            std::int64_t result = 0;
            if (!read_integer(*a, i, &value)) {
                fail(error, "tensor.index", "invalid tensor element index");
                return false;
            }
            if (!checked_mul_i64(value, int_factor, &result)) {
                fail(error, "tensor.overflow", "integer tensor overflow");
                return false;
            }
            if (!tensor_write_int64(*dst, i, result, error))
                return false;
        }
        *out = std::move(dst);
        return true;
    }

    if (a->is_contiguous()) {
        if (a->dtype == TENSOR_F32) {
            const float *source = reinterpret_cast<const float *>(
                a->bytes() + a->offset);
            float *target = reinterpret_cast<float *>(dst->bytes());
            const float narrow = (float)factor;
            if (tensor_simd_avx2_enabled())
                tensor_simd_scale_f32(source, narrow, target, count);
            else
                scalar_scale_f32(source, narrow, target, count);
        } else {
            const double *source = reinterpret_cast<const double *>(
                a->bytes() + a->offset);
            double *target = reinterpret_cast<double *>(dst->bytes());
            if (tensor_simd_avx2_enabled())
                tensor_simd_scale_f64(source, factor, target, count);
            else
                scalar_scale_f64(source, factor, target, count);
        }
        *out = std::move(dst);
        return true;
    }

    if (a->dtype == TENSOR_F32) {
        const float narrow = (float)factor;
        for (std::size_t i = 0; i < count; ++i) {
            float value = (float)tensor_read_double(*a, i);
            if (!tensor_write_double(*dst, i, (double)(value * narrow), error))
                return false;
        }
    } else {
        for (std::size_t i = 0; i < count; ++i) {
            double value = tensor_read_double(*a, i);
            if (!tensor_write_double(*dst, i, value * factor, error))
                return false;
        }
    }
    *out = std::move(dst);
    return true;
}

bool tensor_neg(const tensor_storage_ptr &a, tensor_storage_ptr *out,
                tensor_error *error) {
    if (a && is_integer_dtype(a->dtype))
        return tensor_scale(a, -1.0, true, -1, out, error);
    return tensor_scale(a, -1.0, false, 0, out, error);
}

bool tensor_reduce(const tensor_storage_ptr &a, tensor_reduction_op op,
                   tensor_number *out, tensor_error *error) {
    if (!a) {
        fail(error, "tensor.shape", "cannot reduce an empty tensor");
        return false;
    }
    const std::size_t count = a->count();
    const bool integer = is_integer_dtype(a->dtype);
    if (count == 0) {
        if (op == TENSOR_SUM) {
            out->is_int = integer;
            if (integer)
                out->integer = 0;
            else
                out->real = 0.0;
            return true;
        }
        fail(error, "tensor.shape", "reduction of an empty tensor has no value");
        return false;
    }

    if (integer) {
        std::int64_t first = 0;
        if (!read_integer(*a, 0, &first)) {
            fail(error, "tensor.index", "invalid tensor element index");
            return false;
        }
        if (op == TENSOR_SUM || op == TENSOR_MEAN) {
            std::int64_t sum = 0;
            for (std::size_t i = 0; i < count; ++i) {
                std::int64_t value = 0;
                if (!read_integer(*a, i, &value)) {
                    fail(error, "tensor.index",
                         "invalid tensor element index");
                    return false;
                }
                if (!checked_add_i64(sum, value, &sum)) {
                    fail(error, "tensor.overflow", "integer reduction overflow");
                    return false;
                }
            }
            if (op == TENSOR_MEAN) {
                out->is_int = false;
                out->real = (double)sum / (double)count;
            } else {
                out->is_int = true;
                out->integer = sum;
            }
            return true;
        }
        std::int64_t best = first;
        for (std::size_t i = 1; i < count; ++i) {
            std::int64_t value = 0;
            if (!read_integer(*a, i, &value)) {
                fail(error, "tensor.index", "invalid tensor element index");
                return false;
            }
            if ((op == TENSOR_MIN && value < best) ||
                (op == TENSOR_MAX && value > best))
                best = value;
        }
        out->is_int = true;
        out->integer = best;
        return true;
    }

    const bool simd = tensor_simd_avx2_enabled();
    if (op == TENSOR_SUM || op == TENSOR_MEAN) {
        double sum = 0.0;
        if (a->is_contiguous()) {
            if (a->dtype == TENSOR_F32) {
                const float *source = reinterpret_cast<const float *>(
                    a->bytes() + a->offset);
                if (simd) {
                    sum = tensor_simd_sum_f32(source, count);
                } else {
                    for (std::size_t i = 0; i < count; ++i)
                        sum += (double)source[i];
                }
            } else {
                const double *source = reinterpret_cast<const double *>(
                    a->bytes() + a->offset);
                if (simd) {
                    sum = tensor_simd_sum_f64(source, count);
                } else {
                    for (std::size_t i = 0; i < count; ++i)
                        sum += source[i];
                }
            }
        } else {
            for (std::size_t i = 0; i < count; ++i)
                sum += tensor_read_double(*a, i);
        }
        out->is_int = false;
        out->real = op == TENSOR_MEAN ? sum / (double)count : sum;
        return true;
    }

    double best = 0.0;
    if (a->is_contiguous()) {
        if (a->dtype == TENSOR_F32) {
            const float *source = reinterpret_cast<const float *>(
                a->bytes() + a->offset);
            if (simd) {
                best = op == TENSOR_MIN
                           ? tensor_simd_min_f32(source, count)
                           : tensor_simd_max_f32(source, count);
            } else {
                best = (double)source[0];
                for (std::size_t i = 1; i < count; ++i)
                    best = op == TENSOR_MIN
                               ? std::fmin(best, (double)source[i])
                               : std::fmax(best, (double)source[i]);
            }
        } else {
            const double *source = reinterpret_cast<const double *>(
                a->bytes() + a->offset);
            if (simd) {
                best = op == TENSOR_MIN
                           ? tensor_simd_min_f64(source, count)
                           : tensor_simd_max_f64(source, count);
            } else {
                best = source[0];
                for (std::size_t i = 1; i < count; ++i)
                    best = op == TENSOR_MIN ? std::fmin(best, source[i])
                                            : std::fmax(best, source[i]);
            }
        }
    } else {
        best = tensor_read_double(*a, 0);
        for (std::size_t i = 1; i < count; ++i) {
            double value = tensor_read_double(*a, i);
            best = op == TENSOR_MIN ? std::fmin(best, value)
                                    : std::fmax(best, value);
        }
    }
    out->is_int = false;
    out->real = best;
    return true;
}

bool tensor_matmul(const tensor_storage_ptr &a, const tensor_storage_ptr &b,
                   tensor_storage_ptr *out, tensor_error *error) {
    if (!a || !b) {
        fail(error, "tensor.shape", "cannot multiply an empty tensor");
        return false;
    }
    if (a->rank() != 2 || b->rank() != 2) {
        fail(error, "tensor.rank", "tensor.matmul requires rank-2 operands");
        return false;
    }
    if (a->dtype != b->dtype) {
        fail(error, "tensor.dtype_mismatch",
             "matmul operands must have the same dtype");
        return false;
    }
    if (a->shape[1] != b->shape[0]) {
        fail(error, "tensor.shape_mismatch",
             "matmul inner dimensions do not match");
        return false;
    }
    tensor_storage_ptr left = a;
    tensor_storage_ptr right = b;
    if (!left->is_contiguous()) {
        left = tensor_contiguous_copy(a, error);
        if (!left)
            return false;
    }
    if (!right->is_contiguous()) {
        right = tensor_contiguous_copy(b, error);
        if (!right)
            return false;
    }

    const std::size_t m = a->shape[0];
    const std::size_t k = a->shape[1];
    const std::size_t n = b->shape[1];
    tensor_storage_ptr dst =
        tensor_new_storage(a->dtype, {m, n}, error);
    if (!dst)
        return false;

    if (is_integer_dtype(a->dtype)) {
        for (std::size_t i = 0; i < m; ++i) {
            for (std::size_t j = 0; j < n; ++j) {
                std::int64_t sum = 0;
                for (std::size_t p = 0; p < k; ++p) {
                    std::int64_t lvalue = 0;
                    std::int64_t rvalue = 0;
                    std::int64_t product = 0;
                    if (!read_integer(*left, i * k + p, &lvalue) ||
                        !read_integer(*right, p * n + j, &rvalue)) {
                        fail(error, "tensor.index",
                             "invalid tensor element index");
                        return false;
                    }
                    if (!checked_mul_i64(lvalue, rvalue, &product) ||
                        !checked_add_i64(sum, product, &sum)) {
                        fail(error, "tensor.overflow",
                             "integer matmul overflow");
                        return false;
                    }
                }
                if (!tensor_write_int64(*dst, i * n + j, sum, error))
                    return false;
            }
        }
        *out = std::move(dst);
        return true;
    }

    if (a->dtype == TENSOR_F32) {
        const float *l = reinterpret_cast<const float *>(
            left->bytes() + left->offset);
        const float *r = reinterpret_cast<const float *>(
            right->bytes() + right->offset);
        float *target = reinterpret_cast<float *>(dst->bytes());
        if (tensor_simd_avx2_enabled())
            tensor_simd_matmul_f32(l, r, target, m, k, n);
        else
            scalar_matmul_f32(l, r, target, m, k, n);
    } else {
        const double *l = reinterpret_cast<const double *>(
            left->bytes() + left->offset);
        const double *r = reinterpret_cast<const double *>(
            right->bytes() + right->offset);
        double *target = reinterpret_cast<double *>(dst->bytes());
        if (tensor_simd_avx2_enabled())
            tensor_simd_matmul_f64(l, r, target, m, k, n);
        else
            scalar_matmul_f64(l, r, target, m, k, n);
    }
    *out = std::move(dst);
    return true;
}

double tensor_read_double(const tensor_storage &storage, std::size_t flat) {
    std::size_t byte_offset = 0;
    if (!storage.flat_byte_offset(flat, &byte_offset))
        return 0.0;
    const unsigned char *p = storage.bytes() + byte_offset;
    switch (storage.dtype) {
        case TENSOR_F32: {
            float value = 0.0f;
            std::memcpy(&value, p, sizeof(value));
            return static_cast<double>(value);
        }
        case TENSOR_F64: {
            double value = 0.0;
            std::memcpy(&value, p, sizeof(value));
            return value;
        }
        case TENSOR_I32: {
            std::int32_t value = 0;
            std::memcpy(&value, p, sizeof(value));
            return static_cast<double>(value);
        }
        case TENSOR_I64: {
            std::int64_t value = 0;
            std::memcpy(&value, p, sizeof(value));
            return static_cast<double>(value);
        }
    }
    return 0.0;
}

bool tensor_write_double(tensor_storage &storage, std::size_t flat,
                         double value, tensor_error *error) {
    std::size_t byte_offset = 0;
    if (!storage.flat_byte_offset(flat, &byte_offset)) {
        fail(error, "tensor.index", "tensor index out of range");
        return false;
    }
    unsigned char *p = storage.bytes() + byte_offset;
    switch (storage.dtype) {
        case TENSOR_F32: {
            float converted = static_cast<float>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
        case TENSOR_F64: {
            std::memcpy(p, &value, sizeof(value));
            return true;
        }
        case TENSOR_I32: {
            if (!std::isfinite(value) ||
                value < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
                value > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
                fail(error, "tensor.overflow", "value does not fit i32");
                return false;
            }
            std::int32_t converted = static_cast<std::int32_t>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
        case TENSOR_I64: {
            const double limit = std::ldexp(1.0, 63);
            if (!std::isfinite(value) || value < -limit || value >= limit) {
                fail(error, "tensor.overflow", "value does not fit i64");
                return false;
            }
            std::int64_t converted = static_cast<std::int64_t>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
    }
    fail(error, "tensor.unsupported_dtype", "unsupported tensor dtype");
    return false;
}

bool tensor_write_int64(tensor_storage &storage, std::size_t flat,
                        std::int64_t value, tensor_error *error) {
    std::size_t byte_offset = 0;
    if (!storage.flat_byte_offset(flat, &byte_offset)) {
        fail(error, "tensor.index", "tensor index out of range");
        return false;
    }
    unsigned char *p = storage.bytes() + byte_offset;
    switch (storage.dtype) {
        case TENSOR_I32: {
            if (value < std::numeric_limits<std::int32_t>::min() ||
                value > std::numeric_limits<std::int32_t>::max()) {
                fail(error, "tensor.overflow", "value does not fit i32");
                return false;
            }
            std::int32_t converted = static_cast<std::int32_t>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
        case TENSOR_I64:
            std::memcpy(p, &value, sizeof(value));
            return true;
        case TENSOR_F32: {
            float converted = static_cast<float>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
        case TENSOR_F64: {
            double converted = static_cast<double>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
    }
    fail(error, "tensor.unsupported_dtype", "unsupported tensor dtype");
    return false;
}

bool tensor_equal(const tensor_storage &a, const tensor_storage &b) {
    if (a.dtype != b.dtype || a.shape != b.shape)
        return false;
    const std::size_t count = a.count();
    for (std::size_t i = 0; i < count; ++i) {
        std::size_t left = 0;
        std::size_t right = 0;
        if (!a.flat_byte_offset(i, &left) || !b.flat_byte_offset(i, &right))
            return false;
        const unsigned char *p = a.bytes() + left;
        const unsigned char *q = b.bytes() + right;
        switch (a.dtype) {
            case TENSOR_F32: {
                float x = 0.0f;
                float y = 0.0f;
                std::memcpy(&x, p, sizeof(x));
                std::memcpy(&y, q, sizeof(y));
                if (!(x == y))
                    return false;
                break;
            }
            case TENSOR_F64: {
                double x = 0.0;
                double y = 0.0;
                std::memcpy(&x, p, sizeof(x));
                std::memcpy(&y, q, sizeof(y));
                if (!(x == y))
                    return false;
                break;
            }
            case TENSOR_I32: {
                std::int32_t x = 0;
                std::int32_t y = 0;
                std::memcpy(&x, p, sizeof(x));
                std::memcpy(&y, q, sizeof(y));
                if (x != y)
                    return false;
                break;
            }
            case TENSOR_I64: {
                std::int64_t x = 0;
                std::int64_t y = 0;
                std::memcpy(&x, p, sizeof(x));
                std::memcpy(&y, q, sizeof(y));
                if (x != y)
                    return false;
                break;
            }
        }
    }
    return true;
}

bool tensor_all_close(const tensor_storage &a, const tensor_storage &b,
                      double rtol, double atol) {
    if (a.dtype != b.dtype || a.shape != b.shape)
        return false;
    if (is_integer_dtype(a.dtype))
        return tensor_equal(a, b);
    const std::size_t count = a.count();
    for (std::size_t i = 0; i < count; ++i) {
        const double left = tensor_read_double(a, i);
        const double right = tensor_read_double(b, i);
        if (left == right)
            continue;
        if (std::isnan(left) || std::isnan(right))
            return false;
        if (std::fabs(left - right) > atol + rtol * std::fabs(right))
            return false;
    }
    return true;
}

std::string tensor_to_string(const tensor_storage &storage) {
    std::string out = "<tensor: ";
    out += tensor_dtype_name(storage.dtype);
    out += ", shape=[";
    for (std::size_t i = 0; i < storage.shape.size(); ++i) {
        if (i)
            out += ", ";
        out += std::to_string(storage.shape[i]);
    }
    out += "]>";
    return out;
}
