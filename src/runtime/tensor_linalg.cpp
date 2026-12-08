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
        vector->dtype == TENSOR_I8 || vector->dtype == TENSOR_I16 ||
        vector->dtype == TENSOR_I32 || vector->dtype == TENSOR_I64;
    for (std::size_t i = 0; i < n; ++i) {
        if (integer) {
            std::size_t offset = 0;
            if (!vector->flat_byte_offset(i, &offset)) {
                fail(error, "tensor.index", "invalid vector index");
                return false;
            }
            std::int64_t value = 0;
            if (vector->dtype == TENSOR_I8) {
                std::int8_t narrow = 0;
                std::memcpy(&narrow, vector->bytes() + offset, sizeof(narrow));
                value = narrow;
            } else if (vector->dtype == TENSOR_I16) {
                std::int16_t narrow = 0;
                std::memcpy(&narrow, vector->bytes() + offset, sizeof(narrow));
                value = narrow;
            } else if (vector->dtype == TENSOR_I32) {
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

namespace {

void fail_linalg(tensor_error *error, const char *kind,
                 const std::string &message) {
    if (error)
        error->set(kind, message);
}

double linalg_epsilon(tensor_dtype dtype) {
    return dtype == TENSOR_F32 ? 1.1920929e-7 : 2.220446049250313e-16;
}

bool require_real_matrix(const tensor_storage_ptr &src, const char *op,
                         tensor_error *error) {
    if (!src) {
        fail_linalg(error, "tensor.shape",
                    std::string(op) + " requires a non-empty tensor");
        return false;
    }
    if (src->rank() != 2) {
        fail_linalg(error, "tensor.rank",
                    std::string(op) + " requires a rank-2 matrix");
        return false;
    }
    if (src->dtype != TENSOR_F32 && src->dtype != TENSOR_F64) {
        fail_linalg(error, "tensor.unsupported_dtype",
                    std::string(op) +
                        " requires f32 or f64; use astype(\"f64\")");
        return false;
    }
    return true;
}

bool read_matrix_row_major(const tensor_storage_ptr &src,
                           std::vector<double> *out, double *max_abs,
                           tensor_error *error) {
    const std::size_t rows = src->shape[0];
    const std::size_t cols = src->shape[1];
    out->assign(rows * cols, 0.0);
    double scale = 0.0;
    for (std::size_t i = 0; i < rows; ++i) {
        for (std::size_t j = 0; j < cols; ++j) {
            const double value = tensor_read_double(*src, i * cols + j);
            if (!std::isfinite(value)) {
                fail_linalg(error, "linalg.invalid_value",
                            "linalg input contains NaN or Inf");
                return false;
            }
            (*out)[i * cols + j] = value;
            scale = std::max(scale, std::fabs(value));
        }
    }
    if (max_abs)
        *max_abs = scale;
    return true;
}

bool store_matrix(tensor_storage_ptr *out, tensor_dtype dtype,
                  const std::vector<std::size_t> &shape,
                  const std::vector<double> &values, tensor_error *error) {
    tensor_storage_ptr storage = tensor_new_storage(dtype, shape, error);
    if (!storage)
        return false;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (!tensor_write_double(*storage, i, values[i], error))
            return false;
    }
    *out = std::move(storage);
    return true;
}

/* One-sided Jacobi SVD for m >= n.  Input/output matrices are row-major. */
bool jacobi_svd_core(const std::vector<double> &input, std::size_t m,
                     std::size_t n, double tolerance,
                     std::vector<double> *u_out, std::vector<double> *s_out,
                     std::vector<double> *vt_out, tensor_error *error) {
    if (m < n) {
        fail_linalg(error, "linalg.svd", "internal SVD shape mismatch");
        return false;
    }
    std::vector<double> a(m * n, 0.0);
    for (std::size_t i = 0; i < m; ++i) {
        for (std::size_t j = 0; j < n; ++j)
            a[j * m + i] = input[i * n + j];
    }
    std::vector<double> v(n * n, 0.0);
    for (std::size_t i = 0; i < n; ++i)
        v[i * n + i] = 1.0;

    const std::size_t max_sweeps = 60;
    for (std::size_t sweep = 0; sweep < max_sweeps; ++sweep) {
        std::size_t rotations = 0;
        for (std::size_t p = 0; p + 1 < n; ++p) {
            for (std::size_t q = p + 1; q < n; ++q) {
                double alpha = 0.0;
                double beta = 0.0;
                double gamma = 0.0;
                for (std::size_t i = 0; i < m; ++i) {
                    const double x = a[p * m + i];
                    const double y = a[q * m + i];
                    alpha += x * x;
                    beta += y * y;
                    gamma += x * y;
                }
                if (alpha == 0.0 || beta == 0.0)
                    continue;
                if (std::fabs(gamma) <=
                    tolerance * std::sqrt(alpha) * std::sqrt(beta))
                    continue;

                const double zeta = (beta - alpha) / (2.0 * gamma);
                const double t =
                    (zeta >= 0.0 ? 1.0 : -1.0) /
                    (std::fabs(zeta) + std::sqrt(1.0 + zeta * zeta));
                const double c = 1.0 / std::sqrt(1.0 + t * t);
                const double s = c * t;
                for (std::size_t i = 0; i < m; ++i) {
                    const double x = a[p * m + i];
                    const double y = a[q * m + i];
                    a[p * m + i] = c * x - s * y;
                    a[q * m + i] = s * x + c * y;
                }
                for (std::size_t i = 0; i < n; ++i) {
                    const double x = v[p * n + i];
                    const double y = v[q * n + i];
                    v[p * n + i] = c * x - s * y;
                    v[q * n + i] = s * x + c * y;
                }
                ++rotations;
            }
        }
        if (rotations == 0)
            break;
    }

    std::vector<double> sigma(n, 0.0);
    for (std::size_t j = 0; j < n; ++j) {
        double norm2 = 0.0;
        for (std::size_t i = 0; i < m; ++i)
            norm2 += a[j * m + i] * a[j * m + i];
        sigma[j] = std::sqrt(norm2);
    }
    std::vector<std::size_t> order(n);
    for (std::size_t j = 0; j < n; ++j)
        order[j] = j;
    std::stable_sort(order.begin(), order.end(),
                     [&sigma](std::size_t left, std::size_t right) {
                         if (sigma[left] != sigma[right])
                             return sigma[left] > sigma[right];
                         return left < right;
                     });

    const std::size_t k = n;
    std::vector<double> u(m * k, 0.0);
    std::vector<double> vt(k * n, 0.0);
    s_out->assign(k, 0.0);
    const double max_sigma = sigma[order[0]];
    const double zero_tolerance = max_sigma * 1e-12;
    for (std::size_t j = 0; j < k; ++j) {
        const std::size_t column = order[j];
        const double singular = sigma[column];
        (*s_out)[j] = singular;
        for (std::size_t c = 0; c < n; ++c)
            vt[j * n + c] = v[column * n + c];
        if (singular > zero_tolerance) {
            for (std::size_t i = 0; i < m; ++i)
                u[j * m + i] = a[column * m + i] / singular;
            continue;
        }
        /* Complete a zero singular vector with an orthonormal basis vector so
         * U stays orthonormal for rank-deficient input. */
        bool filled = false;
        for (std::size_t candidate = 0; candidate < m && !filled; ++candidate) {
            std::vector<double> basis(m, 0.0);
            basis[candidate] = 1.0;
            for (std::size_t previous = 0; previous < j; ++previous) {
                double dot = 0.0;
                for (std::size_t i = 0; i < m; ++i)
                    dot += u[previous * m + i] * basis[i];
                for (std::size_t i = 0; i < m; ++i)
                    basis[i] -= dot * u[previous * m + i];
            }
            for (std::size_t previous = 0; previous < j; ++previous) {
                double dot = 0.0;
                for (std::size_t i = 0; i < m; ++i)
                    dot += u[previous * m + i] * basis[i];
                for (std::size_t i = 0; i < m; ++i)
                    basis[i] -= dot * u[previous * m + i];
            }
            double norm2 = 0.0;
            for (double value : basis)
                norm2 += value * value;
            if (norm2 <= 1e-20)
                continue;
            const double inverse = 1.0 / std::sqrt(norm2);
            for (std::size_t i = 0; i < m; ++i)
                u[j * m + i] = basis[i] * inverse;
            filled = true;
        }
    }
    std::vector<double> u_row(m * k, 0.0);
    for (std::size_t i = 0; i < m; ++i)
        for (std::size_t j = 0; j < k; ++j)
            u_row[i * k + j] = u[j * m + i];
    *u_out = std::move(u_row);
    *vt_out = std::move(vt);
    return true;
}

bool svd_any(const std::vector<double> &a, std::size_t m, std::size_t n,
             double tolerance, std::vector<double> *u,
             std::vector<double> *s, std::vector<double> *vt,
             tensor_error *error) {
    if (m >= n)
        return jacobi_svd_core(a, m, n, tolerance, u, s, vt, error);

    std::vector<double> transposed(n * m, 0.0);
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t j = 0; j < m; ++j)
            transposed[i * m + j] = a[j * n + i];

    std::vector<double> transposed_u;
    std::vector<double> transposed_s;
    std::vector<double> transposed_vt;
    if (!jacobi_svd_core(transposed, n, m, tolerance, &transposed_u,
                         &transposed_s, &transposed_vt, error))
        return false;

    const std::size_t k = m;
    std::vector<double> result_u(m * k, 0.0);
    std::vector<double> result_vt(k * n, 0.0);
    for (std::size_t i = 0; i < m; ++i)
        for (std::size_t j = 0; j < k; ++j)
            result_u[i * k + j] = transposed_vt[j * m + i];
    for (std::size_t j = 0; j < k; ++j)
        for (std::size_t i = 0; i < n; ++i)
            result_vt[j * n + i] = transposed_u[i * k + j];
    *u = std::move(result_u);
    *s = std::move(transposed_s);
    *vt = std::move(result_vt);
    return true;
}

} // namespace

bool tensor_qr(const tensor_storage_ptr &src, tensor_storage_ptr *q,
               tensor_storage_ptr *r, tensor_error *error) {
    if (!require_real_matrix(src, "qr", error))
        return false;
    const std::size_t m = src->shape[0];
    const std::size_t n = src->shape[1];
    const std::size_t k = std::min(m, n);

    std::vector<double> a;
    double max_abs = 0.0;
    if (!read_matrix_row_major(src, &a, &max_abs, error))
        return false;

    const double scale = max_abs == 0.0 ? 1.0 : max_abs;
    const double tolerance =
        scale * static_cast<double>(std::max(m, n)) *
        linalg_epsilon(src->dtype) * 16.0;

    std::vector<double> house(m * k, 0.0);
    std::vector<double> tau(k, 0.0);
    for (std::size_t j = 0; j < k; ++j) {
        double norm2 = 0.0;
        for (std::size_t i = j; i < m; ++i)
            norm2 += a[i * n + j] * a[i * n + j];
        if (norm2 <= tolerance * tolerance)
            continue;
        const double norm = std::sqrt(norm2);
        const double alpha = a[j * n + j] >= 0.0 ? -norm : norm;
        for (std::size_t i = j; i < m; ++i)
            house[i * k + j] = a[i * n + j];
        house[j * k + j] -= alpha;
        double vnorm2 = 0.0;
        for (std::size_t i = j; i < m; ++i)
            vnorm2 += house[i * k + j] * house[i * k + j];
        if (vnorm2 <= tolerance * tolerance)
            continue;
        tau[j] = 2.0 / vnorm2;
        for (std::size_t c = j; c < n; ++c) {
            double dot = 0.0;
            for (std::size_t i = j; i < m; ++i)
                dot += house[i * k + j] * a[i * n + c];
            const double factor = tau[j] * dot;
            for (std::size_t i = j; i < m; ++i)
                a[i * n + c] -= factor * house[i * k + j];
        }
    }

    std::vector<double> r_values(k * n, 0.0);
    for (std::size_t i = 0; i < k; ++i)
        for (std::size_t j = i; j < n; ++j)
            r_values[i * n + j] = a[i * n + j];

    std::vector<double> q_values(m * k, 0.0);
    for (std::size_t i = 0; i < k; ++i)
        q_values[i * k + i] = 1.0;
    for (std::size_t step = k; step-- > 0;) {
        if (tau[step] == 0.0)
            continue;
        for (std::size_t c = 0; c < k; ++c) {
            double dot = 0.0;
            for (std::size_t i = step; i < m; ++i)
                dot += house[i * k + step] * q_values[i * k + c];
            const double factor = tau[step] * dot;
            for (std::size_t i = step; i < m; ++i)
                q_values[i * k + c] -= factor * house[i * k + step];
        }
    }

    if (!store_matrix(q, src->dtype, {m, k}, q_values, error))
        return false;
    if (!store_matrix(r, src->dtype, {k, n}, r_values, error))
        return false;
    return true;
}

bool tensor_cholesky(const tensor_storage_ptr &src, tensor_storage_ptr *out,
                     tensor_error *error) {
    if (!require_real_matrix(src, "cholesky", error))
        return false;
    const std::size_t n = src->shape[0];
    if (src->shape[0] != src->shape[1]) {
        fail_linalg(error, "linalg.not_square",
                    "cholesky requires a square matrix");
        return false;
    }

    std::vector<double> a;
    double max_abs = 0.0;
    if (!read_matrix_row_major(src, &a, &max_abs, error))
        return false;
    const double tolerance =
        max_abs * static_cast<double>(std::max<std::size_t>(n, 1)) *
        linalg_epsilon(src->dtype) * 16.0;

    std::vector<double> lower(n * n, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j <= i; ++j) {
            double sum = a[i * n + j];
            for (std::size_t c = 0; c < j; ++c)
                sum -= lower[i * n + c] * lower[j * n + c];
            if (i == j) {
                if (sum <= tolerance) {
                    fail_linalg(
                        error, "linalg.not_positive_definite",
                        "cholesky requires a positive-definite matrix");
                    return false;
                }
                lower[i * n + j] = std::sqrt(sum);
            } else {
                if (lower[j * n + j] <= tolerance) {
                    fail_linalg(
                        error, "linalg.not_positive_definite",
                        "cholesky requires a positive-definite matrix");
                    return false;
                }
                lower[i * n + j] = sum / lower[j * n + j];
            }
        }
    }
    return store_matrix(out, src->dtype, {n, n}, lower, error);
}

bool tensor_svd(const tensor_storage_ptr &src, tensor_storage_ptr *u,
                tensor_storage_ptr *s, tensor_storage_ptr *vt,
                tensor_error *error) {
    if (!require_real_matrix(src, "svd", error))
        return false;
    const std::size_t m = src->shape[0];
    const std::size_t n = src->shape[1];
    const std::size_t k = std::min(m, n);

    std::vector<double> a;
    double max_abs = 0.0;
    if (!read_matrix_row_major(src, &a, &max_abs, error))
        return false;
    if (k == 0) {
        if (!store_matrix(u, src->dtype, {m, 0}, {}, error))
            return false;
        if (!store_matrix(s, src->dtype, {0}, {}, error))
            return false;
        return store_matrix(vt, src->dtype, {0, n}, {}, error);
    }
    const double tolerance =
        linalg_epsilon(src->dtype) * 8.0;
    std::vector<double> u_values;
    std::vector<double> s_values;
    std::vector<double> vt_values;
    if (!svd_any(a, m, n, tolerance, &u_values, &s_values, &vt_values, error))
        return false;
    if (!store_matrix(u, src->dtype, {m, k}, u_values, error))
        return false;
    if (!store_matrix(s, src->dtype, {k}, s_values, error))
        return false;
    return store_matrix(vt, src->dtype, {k, n}, vt_values, error);
}

bool tensor_lstsq(const tensor_storage_ptr &a, const tensor_storage_ptr &b,
                  tensor_storage_ptr *out, tensor_error *error) {
    if (!require_real_matrix(a, "lstsq", error))
        return false;
    if (!b) {
        fail_linalg(error, "tensor.shape",
                    "lstsq requires a non-empty right-hand side");
        return false;
    }
    if (b->rank() != 1) {
        fail_linalg(error, "tensor.rank",
                    "lstsq requires a rank-1 right-hand side");
        return false;
    }
    if (tensor_dtype_is_complex(b->dtype)) {
        fail_linalg(error, "tensor.unsupported_dtype",
                    "lstsq requires a real right-hand side");
        return false;
    }
    const std::size_t m = a->shape[0];
    const std::size_t n = a->shape[1];
    if (m < n) {
        fail_linalg(error, "linalg.shape_mismatch",
                    "lstsq requires rows >= columns");
        return false;
    }
    if (b->count() != m) {
        fail_linalg(error, "tensor.shape_mismatch",
                    "lstsq RHS length does not match");
        return false;
    }

    std::vector<double> matrix;
    double max_abs = 0.0;
    if (!read_matrix_row_major(a, &matrix, &max_abs, error))
        return false;
    if (n == 0)
        return store_matrix(out, a->dtype, {0}, {}, error);

    std::vector<double> rhs(m, 0.0);
    for (std::size_t i = 0; i < m; ++i)
        rhs[i] = tensor_read_double(*b, i);

    std::vector<double> u_values;
    std::vector<double> s_values;
    std::vector<double> vt_values;
    if (!svd_any(matrix, m, n, linalg_epsilon(a->dtype) * 8.0, &u_values,
                 &s_values, &vt_values, error))
        return false;

    const double largest = s_values.empty() ? 0.0 : s_values[0];
    const double tolerance =
        linalg_epsilon(a->dtype) * static_cast<double>(std::max(m, n)) * largest;
    std::vector<double> solution(n, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        if (s_values[i] <= tolerance || s_values[i] == 0.0)
            continue;
        double projection = 0.0;
        for (std::size_t row = 0; row < m; ++row)
            projection += u_values[row * n + i] * rhs[row];
        projection /= s_values[i];
        for (std::size_t col = 0; col < n; ++col)
            solution[col] += projection * vt_values[i * n + col];
    }
    return store_matrix(out, a->dtype, {n}, solution, error);
}
