#include "tensor_linalg.h"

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

double pivot_epsilon(tensor_dtype dtype) {
    return dtype == TENSOR_F32 ? 1.1920929e-7 : 2.220446049250313e-16;
}

} // namespace

bool tensor_lu_factor(const tensor_storage_ptr &src, tensor_lu *out,
                      tensor_error *error) {
    if (!src) {
        fail(error, "tensor.shape", "cannot factor an empty tensor");
        return false;
    }
    if (src->rank() != 2 || src->shape[0] != src->shape[1]) {
        fail(error, "linalg.not_square", "LU requires a square matrix");
        return false;
    }
    if (src->dtype != TENSOR_F32 && src->dtype != TENSOR_F64) {
        fail(error, "tensor.unsupported_dtype",
             "linalg requires f32 or f64; use astype(\"f64\")");
        return false;
    }

    const std::size_t n = src->shape[0];
    out->dtype = src->dtype;
    out->n = n;
    out->data.assign(n * n, 0.0);
    out->pivots.resize(n);
    out->sign = 1.0;
    out->singular = false;

    double max_abs = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < n; ++j) {
            const double value = tensor_read_double(*src, i * n + j);
            if (!std::isfinite(value)) {
                fail(error, "linalg.invalid_value",
                     "linalg input contains NaN or Inf");
                return false;
            }
            max_abs = std::max(max_abs, std::fabs(value));
            out->data[i * n + j] = value;
        }
    }
    if (n == 0)
        return true;

    const double scale = std::max(1.0, max_abs);
    const double tolerance =
        scale * (double)std::max<std::size_t>(n, 1) * pivot_epsilon(src->dtype) *
        16.0;

    for (std::size_t k = 0; k < n; ++k) {
        std::size_t pivot = k;
        double pivot_abs = std::fabs(out->data[k * n + k]);
        for (std::size_t i = k + 1; i < n; ++i) {
            const double candidate = std::fabs(out->data[i * n + k]);
            if (candidate > pivot_abs) {
                pivot = i;
                pivot_abs = candidate;
            }
        }
        out->pivots[k] = pivot;
        if (pivot != k) {
            for (std::size_t j = 0; j < n; ++j)
                std::swap(out->data[k * n + j], out->data[pivot * n + j]);
            out->sign = -out->sign;
        }

        const double pivot_value = out->data[k * n + k];
        if (std::fabs(pivot_value) <= tolerance) {
            out->singular = true;
            return true;
        }
        for (std::size_t i = k + 1; i < n; ++i) {
            const double factor = out->data[i * n + k] / pivot_value;
            out->data[i * n + k] = factor;
            for (std::size_t j = k + 1; j < n; ++j)
                out->data[i * n + j] -= factor * out->data[k * n + j];
        }
    }
    return true;
}

bool tensor_lu_det(const tensor_lu &factor, double *out, tensor_error *error) {
    if (!out) {
        fail(error, "tensor.shape", "missing determinant output");
        return false;
    }
    if (factor.singular) {
        *out = 0.0;
        return true;
    }
    double determinant = factor.sign;
    for (std::size_t i = 0; i < factor.n; ++i)
        determinant *= factor.data[i * factor.n + i];
    *out = determinant;
    return true;
}

bool tensor_lu_solve(const tensor_lu &factor, const tensor_storage_ptr &rhs,
                     tensor_storage_ptr *out, tensor_error *error) {
    if (!rhs) {
        fail(error, "tensor.shape", "cannot solve an empty right-hand side");
        return false;
    }
    if (rhs->dtype != factor.dtype) {
        fail(error, "tensor.dtype_mismatch",
             "solve operands must have the same dtype");
        return false;
    }

    std::size_t columns = 1;
    if (rhs->rank() == 1) {
        if (rhs->shape[0] != factor.n) {
            fail(error, "tensor.shape_mismatch",
                 "solve right-hand side length does not match");
            return false;
        }
    } else if (rhs->rank() == 2) {
        if (rhs->shape[0] != factor.n) {
            fail(error, "tensor.shape_mismatch",
                 "solve right-hand side row count does not match");
            return false;
        }
        columns = rhs->shape[1];
    } else {
        fail(error, "tensor.shape_mismatch",
             "solve right-hand side must be rank 1 or 2");
        return false;
    }
    if (factor.singular) {
        fail(error, "linalg.singular", "matrix is singular");
        return false;
    }

    const std::size_t n = factor.n;
    std::vector<double> values(n * columns, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < columns; ++j) {
            const double value =
                tensor_read_double(*rhs, i * columns + j);
            if (!std::isfinite(value)) {
                fail(error, "linalg.invalid_value",
                     "solve right-hand side contains NaN or Inf");
                return false;
            }
            values[i * columns + j] = value;
        }
    }

    /* Apply the recorded row exchanges, then solve L*y = P*b and U*x = y. */
    for (std::size_t k = 0; k < n; ++k) {
        const std::size_t pivot = factor.pivots[k];
        if (pivot == k)
            continue;
        for (std::size_t j = 0; j < columns; ++j)
            std::swap(values[k * columns + j],
                      values[pivot * columns + j]);
    }
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            const double factor_value = factor.data[i * n + j];
            for (std::size_t c = 0; c < columns; ++c)
                values[i * columns + c] -=
                    factor_value * values[j * columns + c];
        }
    }
    for (std::size_t i = n; i-- > 0;) {
        for (std::size_t j = i + 1; j < n; ++j) {
            const double factor_value = factor.data[i * n + j];
            for (std::size_t c = 0; c < columns; ++c)
                values[i * columns + c] -=
                    factor_value * values[j * columns + c];
        }
        const double pivot = factor.data[i * n + i];
        for (std::size_t c = 0; c < columns; ++c)
            values[i * columns + c] /= pivot;
    }

    tensor_storage_ptr result =
        tensor_new_storage(factor.dtype, rhs->shape, error);
    if (!result)
        return false;
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < columns; ++j) {
            if (!tensor_write_double(*result, i * columns + j,
                                     values[i * columns + j], error))
                return false;
        }
    }
    *out = std::move(result);
    return true;
}

bool tensor_lu_inverse(const tensor_lu &factor, tensor_storage_ptr *out,
                       tensor_error *error) {
    if (factor.singular) {
        fail(error, "linalg.singular", "matrix is singular");
        return false;
    }
    tensor_storage_ptr identity =
        tensor_new_storage(factor.dtype, {factor.n, factor.n}, error);
    if (!identity)
        return false;
    for (std::size_t i = 0; i < factor.n; ++i) {
        if (!tensor_write_double(*identity, i * factor.n + i, 1.0, error))
            return false;
    }
    return tensor_lu_solve(factor, identity, out, error);
}

bool tensor_identity(tensor_dtype dtype, std::size_t n,
                     tensor_storage_ptr *out, tensor_error *error) {
    tensor_storage_ptr result =
        tensor_new_storage(dtype, {n, n}, error);
    if (!result)
        return false;
    for (std::size_t i = 0; i < n; ++i) {
        if (!tensor_write_double(*result, i * n + i, 1.0, error))
            return false;
    }
    *out = std::move(result);
    return true;
}

bool tensor_diag(const tensor_storage_ptr &vector, tensor_storage_ptr *out,
                 tensor_error *error) {
    if (!vector) {
        fail(error, "tensor.shape", "cannot build diag from an empty tensor");
        return false;
    }
    if (vector->rank() != 1) {
        fail(error, "tensor.rank", "diag requires a rank-1 vector");
        return false;
    }
    const std::size_t n = vector->count();
    tensor_storage_ptr result =
        tensor_new_storage(vector->dtype, {n, n}, error);
    if (!result)
        return false;

    const bool integer =
        vector->dtype == TENSOR_I32 || vector->dtype == TENSOR_I64;
    for (std::size_t i = 0; i < n; ++i) {
        if (integer) {
            std::size_t offset = 0;
            if (!vector->flat_byte_offset(i, &offset)) {
                fail(error, "tensor.index", "invalid vector index");
                return false;
            }
            std::int64_t value = 0;
            if (vector->dtype == TENSOR_I32) {
                std::int32_t narrow = 0;
                std::memcpy(&narrow, vector->bytes() + offset, sizeof(narrow));
                value = narrow;
            } else {
                std::memcpy(&value, vector->bytes() + offset, sizeof(value));
            }
            if (!tensor_write_int64(*result, i * n + i, value, error))
                return false;
        } else if (!tensor_write_double(
                       *result, i * n + i, tensor_read_double(*vector, i),
                       error)) {
            return false;
        }
    }
    *out = std::move(result);
    return true;
}
