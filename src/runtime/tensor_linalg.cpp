#include "tensor_linalg.h"

#include <algorithm>
#include <cmath>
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
