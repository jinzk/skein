#include "tensor.h"
#include "tensor_kernels.h"
#include "tensor_simd.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace {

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


} // namespace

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
             "tensor.div requires real or complex floating dtypes");
        return false;
    }
    tensor_storage_ptr dst = tensor_new_storage(a->dtype, a->shape, error);
    if (!dst)
        return false;
    const std::size_t count = a->count();
    if (tensor_dtype_is_complex(a->dtype)) {
        for (std::size_t i = 0; i < count; ++i) {
            double ar = 0.0, ai = 0.0, br = 0.0, bi = 0.0;
            if (!tensor_read_pair(*a, i, &ar, &ai) ||
                !tensor_read_pair(*b, i, &br, &bi)) {
                fail(error, "tensor.index", "invalid tensor element index");
                return false;
            }
            double rr = 0.0, ri = 0.0;
            switch (op) {
                case TENSOR_ADD: rr = ar + br; ri = ai + bi; break;
                case TENSOR_SUB: rr = ar - br; ri = ai - bi; break;
                case TENSOR_MUL:
                    rr = ar * br - ai * bi;
                    ri = ar * bi + ai * br;
                    break;
                case TENSOR_DIV: {
                    const double denom = br * br + bi * bi;
                    if (denom == 0.0) {
                        fail(error, "tensor.invalid_value",
                             "complex division by zero");
                        return false;
                    }
                    rr = (ar * br + ai * bi) / denom;
                    ri = (ai * br - ar * bi) / denom;
                    break;
                }
            }
            if (!tensor_write_pair(*dst, i, rr, ri, error))
                return false;
        }
        *out = std::move(dst);
        return true;
    }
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
                tensor_kernel_binary_f32(left, right, target, count, op);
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
                tensor_kernel_binary_f64(left, right, target, count, op);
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

    if (tensor_dtype_is_complex(a->dtype)) {
        for (std::size_t i = 0; i < count; ++i) {
            double re = 0.0, im = 0.0;
            if (!tensor_read_pair(*a, i, &re, &im)) {
                fail(error, "tensor.index", "invalid tensor element index");
                return false;
            }
            if (!tensor_write_pair(*dst, i, re * factor, im * factor, error))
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
                tensor_kernel_scale_f32(source, narrow, target, count);
        } else {
            const double *source = reinterpret_cast<const double *>(
                a->bytes() + a->offset);
            double *target = reinterpret_cast<double *>(dst->bytes());
            if (tensor_simd_avx2_enabled())
                tensor_simd_scale_f64(source, factor, target, count);
            else
                tensor_kernel_scale_f64(source, factor, target, count);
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
    if (tensor_dtype_is_complex(a->dtype)) {
        fail(error, "tensor.unsupported_dtype",
             "complex reductions require an explicit real/imag component");
        return false;
    }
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
                sum = simd ? tensor_simd_sum_f32(source, count)
                           : tensor_kernel_sum_f32(source, count);
            } else {
                const double *source = reinterpret_cast<const double *>(
                    a->bytes() + a->offset);
                sum = simd ? tensor_simd_sum_f64(source, count)
                           : tensor_kernel_sum_f64(source, count);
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
            best = simd
                       ? (op == TENSOR_MIN
                              ? tensor_simd_min_f32(source, count)
                              : tensor_simd_max_f32(source, count))
                       : (op == TENSOR_MIN
                              ? tensor_kernel_min_f32(source, count)
                              : tensor_kernel_max_f32(source, count));
        } else {
            const double *source = reinterpret_cast<const double *>(
                a->bytes() + a->offset);
            best = simd
                       ? (op == TENSOR_MIN
                              ? tensor_simd_min_f64(source, count)
                              : tensor_simd_max_f64(source, count))
                       : (op == TENSOR_MIN
                              ? tensor_kernel_min_f64(source, count)
                              : tensor_kernel_max_f64(source, count));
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

    if (tensor_dtype_is_complex(a->dtype)) {
        for (std::size_t i = 0; i < m; ++i) {
            for (std::size_t j = 0; j < n; ++j) {
                double sum_re = 0.0;
                double sum_im = 0.0;
                for (std::size_t p = 0; p < k; ++p) {
                    double lr = 0.0, li = 0.0, rr = 0.0, ri = 0.0;
                    if (!tensor_read_pair(*left, i * k + p, &lr, &li) ||
                        !tensor_read_pair(*right, p * n + j, &rr, &ri)) {
                        fail(error, "tensor.index",
                             "invalid tensor element index");
                        return false;
                    }
                    sum_re += lr * rr - li * ri;
                    sum_im += lr * ri + li * rr;
                }
                if (!tensor_write_pair(*dst, i * n + j, sum_re, sum_im,
                                       error))
                    return false;
            }
        }
        *out = std::move(dst);
        return true;
    }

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
            tensor_kernel_matmul_f32(l, r, target, m, k, n);
    } else {
        const double *l = reinterpret_cast<const double *>(
            left->bytes() + left->offset);
        const double *r = reinterpret_cast<const double *>(
            right->bytes() + right->offset);
        double *target = reinterpret_cast<double *>(dst->bytes());
        if (tensor_simd_avx2_enabled())
            tensor_simd_matmul_f64(l, r, target, m, k, n);
        else
            tensor_kernel_matmul_f64(l, r, target, m, k, n);
    }
    *out = std::move(dst);
    return true;
}

