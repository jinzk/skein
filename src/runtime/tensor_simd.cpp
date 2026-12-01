#include "tensor_simd.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifndef SKEIN_SIMD
#define SKEIN_SIMD 0
#endif

#if SKEIN_SIMD && (defined(__x86_64__) || defined(_M_X64)) && \
    (defined(__GNUC__) || defined(__clang__))
#define SKEIN_TENSOR_AVX2 1
#include <immintrin.h>
#define SKEIN_AVX2_TARGET __attribute__((target("avx2")))
#else
#define SKEIN_TENSOR_AVX2 0
#define SKEIN_AVX2_TARGET
#endif

namespace {

#if SKEIN_TENSOR_AVX2
bool avx2_available() {
    static const bool available = [] {
        __builtin_cpu_init();
        return __builtin_cpu_supports("avx2") != 0;
    }();
    return available;
}
#endif

[[maybe_unused]] void scalar_add_f32(const float *a, const float *b, float *out,
                    std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] + b[i];
}
[[maybe_unused]] void scalar_add_f64(const double *a, const double *b, double *out,
                    std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] + b[i];
}
[[maybe_unused]] void scalar_sub_f32(const float *a, const float *b, float *out,
                    std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] - b[i];
}
[[maybe_unused]] void scalar_sub_f64(const double *a, const double *b, double *out,
                    std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] - b[i];
}
[[maybe_unused]] void scalar_mul_f32(const float *a, const float *b, float *out,
                    std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] * b[i];
}
[[maybe_unused]] void scalar_mul_f64(const double *a, const double *b, double *out,
                    std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] * b[i];
}
[[maybe_unused]] void scalar_div_f32(const float *a, const float *b, float *out,
                    std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] / b[i];
}
[[maybe_unused]] void scalar_div_f64(const double *a, const double *b, double *out,
                    std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] / b[i];
}
[[maybe_unused]] void scalar_scale_f32(const float *a, float factor, float *out,
                      std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] * factor;
}
[[maybe_unused]] void scalar_scale_f64(const double *a, double factor, double *out,
                      std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] * factor;
}

[[maybe_unused]] void scalar_matmul_f32(const float *a, const float *b,
                                        float *out, std::size_t m,
                                        std::size_t k, std::size_t n) {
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

[[maybe_unused]] void scalar_matmul_f64(const double *a, const double *b,
                                        double *out, std::size_t m,
                                        std::size_t k, std::size_t n) {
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

[[maybe_unused]] double scalar_sum_f32(const float *a, std::size_t count) {
    double sum = 0.0;
    for (std::size_t i = 0; i < count; ++i)
        sum += (double)a[i];
    return sum;
}
[[maybe_unused]] double scalar_sum_f64(const double *a, std::size_t count) {
    double sum = 0.0;
    for (std::size_t i = 0; i < count; ++i)
        sum += a[i];
    return sum;
}
[[maybe_unused]] double scalar_min_f32(const float *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    double result = (double)a[0];
    for (std::size_t i = 1; i < count; ++i)
        result = std::fmin(result, (double)a[i]);
    return result;
}
[[maybe_unused]] double scalar_min_f64(const double *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    double result = a[0];
    for (std::size_t i = 1; i < count; ++i)
        result = std::fmin(result, a[i]);
    return result;
}
[[maybe_unused]] double scalar_max_f32(const float *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    double result = (double)a[0];
    for (std::size_t i = 1; i < count; ++i)
        result = std::fmax(result, (double)a[i]);
    return result;
}
[[maybe_unused]] double scalar_max_f64(const double *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    double result = a[0];
    for (std::size_t i = 1; i < count; ++i)
        result = std::fmax(result, a[i]);
    return result;
}

#if SKEIN_TENSOR_AVX2
SKEIN_AVX2_TARGET void add_f32(const float *a, const float *b, float *out,
                               std::size_t count) {
    std::size_t i = 0;
    for (; i + 8 <= count; i += 8)
        _mm256_storeu_ps(out + i,
                         _mm256_add_ps(_mm256_loadu_ps(a + i),
                                       _mm256_loadu_ps(b + i)));
    for (; i < count; ++i)
        out[i] = a[i] + b[i];
}

SKEIN_AVX2_TARGET void add_f64(const double *a, const double *b, double *out,
                               std::size_t count) {
    std::size_t i = 0;
    for (; i + 4 <= count; i += 4)
        _mm256_storeu_pd(out + i,
                         _mm256_add_pd(_mm256_loadu_pd(a + i),
                                       _mm256_loadu_pd(b + i)));
    for (; i < count; ++i)
        out[i] = a[i] + b[i];
}

SKEIN_AVX2_TARGET void sub_f32(const float *a, const float *b, float *out,
                               std::size_t count) {
    std::size_t i = 0;
    for (; i + 8 <= count; i += 8)
        _mm256_storeu_ps(out + i,
                         _mm256_sub_ps(_mm256_loadu_ps(a + i),
                                       _mm256_loadu_ps(b + i)));
    for (; i < count; ++i)
        out[i] = a[i] - b[i];
}

SKEIN_AVX2_TARGET void sub_f64(const double *a, const double *b, double *out,
                               std::size_t count) {
    std::size_t i = 0;
    for (; i + 4 <= count; i += 4)
        _mm256_storeu_pd(out + i,
                         _mm256_sub_pd(_mm256_loadu_pd(a + i),
                                       _mm256_loadu_pd(b + i)));
    for (; i < count; ++i)
        out[i] = a[i] - b[i];
}

SKEIN_AVX2_TARGET void mul_f32(const float *a, const float *b, float *out,
                               std::size_t count) {
    std::size_t i = 0;
    for (; i + 8 <= count; i += 8)
        _mm256_storeu_ps(out + i,
                         _mm256_mul_ps(_mm256_loadu_ps(a + i),
                                       _mm256_loadu_ps(b + i)));
    for (; i < count; ++i)
        out[i] = a[i] * b[i];
}

SKEIN_AVX2_TARGET void mul_f64(const double *a, const double *b, double *out,
                               std::size_t count) {
    std::size_t i = 0;
    for (; i + 4 <= count; i += 4)
        _mm256_storeu_pd(out + i,
                         _mm256_mul_pd(_mm256_loadu_pd(a + i),
                                       _mm256_loadu_pd(b + i)));
    for (; i < count; ++i)
        out[i] = a[i] * b[i];
}

SKEIN_AVX2_TARGET void div_f32(const float *a, const float *b, float *out,
                               std::size_t count) {
    std::size_t i = 0;
    for (; i + 8 <= count; i += 8)
        _mm256_storeu_ps(out + i,
                         _mm256_div_ps(_mm256_loadu_ps(a + i),
                                       _mm256_loadu_ps(b + i)));
    for (; i < count; ++i)
        out[i] = a[i] / b[i];
}

SKEIN_AVX2_TARGET void div_f64(const double *a, const double *b, double *out,
                               std::size_t count) {
    std::size_t i = 0;
    for (; i + 4 <= count; i += 4)
        _mm256_storeu_pd(out + i,
                         _mm256_div_pd(_mm256_loadu_pd(a + i),
                                       _mm256_loadu_pd(b + i)));
    for (; i < count; ++i)
        out[i] = a[i] / b[i];
}

SKEIN_AVX2_TARGET void scale_f32(const float *a, float factor, float *out,
                                 std::size_t count) {
    const __m256 factor_vector = _mm256_set1_ps(factor);
    std::size_t i = 0;
    for (; i + 8 <= count; i += 8)
        _mm256_storeu_ps(out + i,
                         _mm256_mul_ps(_mm256_loadu_ps(a + i), factor_vector));
    for (; i < count; ++i)
        out[i] = a[i] * factor;
}

SKEIN_AVX2_TARGET void scale_f64(const double *a, double factor, double *out,
                                 std::size_t count) {
    const __m256d factor_vector = _mm256_set1_pd(factor);
    std::size_t i = 0;
    for (; i + 4 <= count; i += 4)
        _mm256_storeu_pd(out + i,
                         _mm256_mul_pd(_mm256_loadu_pd(a + i), factor_vector));
    for (; i < count; ++i)
        out[i] = a[i] * factor;
}

SKEIN_AVX2_TARGET double sum_f32(const float *a, std::size_t count) {
    __m256d low = _mm256_setzero_pd();
    __m256d high = _mm256_setzero_pd();
    std::size_t i = 0;
    for (; i + 8 <= count; i += 8) {
        __m256 values = _mm256_loadu_ps(a + i);
        low = _mm256_add_pd(
            low, _mm256_cvtps_pd(_mm256_castps256_ps128(values)));
        high = _mm256_add_pd(
            high, _mm256_cvtps_pd(_mm256_extractf128_ps(values, 1)));
    }
    double lanes[4];
    _mm256_storeu_pd(lanes, _mm256_add_pd(low, high));
    double sum = lanes[0] + lanes[1] + lanes[2] + lanes[3];
    for (; i < count; ++i)
        sum += (double)a[i];
    return sum;
}

SKEIN_AVX2_TARGET double sum_f64(const double *a, std::size_t count) {
    __m256d accumulator = _mm256_setzero_pd();
    std::size_t i = 0;
    for (; i + 4 <= count; i += 4)
        accumulator =
            _mm256_add_pd(accumulator, _mm256_loadu_pd(a + i));
    double lanes[4];
    _mm256_storeu_pd(lanes, accumulator);
    double sum = lanes[0] + lanes[1] + lanes[2] + lanes[3];
    for (; i < count; ++i)
        sum += a[i];
    return sum;
}

SKEIN_AVX2_TARGET double min_f32(const float *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    __m256 accumulator = _mm256_set1_ps(a[0]);
    std::size_t i = 1;
    for (; i + 8 <= count; i += 8)
        accumulator =
            _mm256_min_ps(accumulator, _mm256_loadu_ps(a + i));
    float lanes[8];
    _mm256_storeu_ps(lanes, accumulator);
    double result = (double)a[0];
    for (float value : lanes)
        result = std::fmin(result, (double)value);
    for (; i < count; ++i)
        result = std::fmin(result, (double)a[i]);
    return result;
}

SKEIN_AVX2_TARGET double min_f64(const double *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    __m256d accumulator = _mm256_set1_pd(a[0]);
    std::size_t i = 1;
    for (; i + 4 <= count; i += 4)
        accumulator =
            _mm256_min_pd(accumulator, _mm256_loadu_pd(a + i));
    double lanes[4];
    _mm256_storeu_pd(lanes, accumulator);
    double result = a[0];
    for (double value : lanes)
        result = std::fmin(result, value);
    for (; i < count; ++i)
        result = std::fmin(result, a[i]);
    return result;
}

SKEIN_AVX2_TARGET double max_f32(const float *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    __m256 accumulator = _mm256_set1_ps(a[0]);
    std::size_t i = 1;
    for (; i + 8 <= count; i += 8)
        accumulator =
            _mm256_max_ps(accumulator, _mm256_loadu_ps(a + i));
    float lanes[8];
    _mm256_storeu_ps(lanes, accumulator);
    double result = (double)a[0];
    for (float value : lanes)
        result = std::fmax(result, (double)value);
    for (; i < count; ++i)
        result = std::fmax(result, (double)a[i]);
    return result;
}

SKEIN_AVX2_TARGET double max_f64(const double *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    __m256d accumulator = _mm256_set1_pd(a[0]);
    std::size_t i = 1;
    for (; i + 4 <= count; i += 4)
        accumulator =
            _mm256_max_pd(accumulator, _mm256_loadu_pd(a + i));
    double lanes[4];
    _mm256_storeu_pd(lanes, accumulator);
    double result = a[0];
    for (double value : lanes)
        result = std::fmax(result, value);
    for (; i < count; ++i)
        result = std::fmax(result, a[i]);
    return result;
}

SKEIN_AVX2_TARGET void matmul_f32(const float *a, const float *b, float *out,
                                  std::size_t m, std::size_t k,
                                  std::size_t n) {
    std::vector<double> row(n, 0.0);
    for (std::size_t i = 0; i < m; ++i) {
        std::fill(row.begin(), row.end(), 0.0);
        for (std::size_t p = 0; p < k; ++p) {
            const __m256d factor = _mm256_set1_pd((double)a[i * k + p]);
            std::size_t j = 0;
            for (; j + 4 <= n; j += 4) {
                __m256d values = _mm256_cvtps_pd(
                    _mm_loadu_ps(b + p * n + j));
                __m256d accumulated = _mm256_loadu_pd(row.data() + j);
                accumulated = _mm256_add_pd(
                    accumulated, _mm256_mul_pd(factor, values));
                _mm256_storeu_pd(row.data() + j, accumulated);
            }
            for (; j < n; ++j)
                row[j] += (double)a[i * k + p] * (double)b[p * n + j];
        }
        for (std::size_t j = 0; j < n; ++j)
            out[i * n + j] = (float)row[j];
    }
}

SKEIN_AVX2_TARGET void matmul_f64(const double *a, const double *b,
                                  double *out, std::size_t m, std::size_t k,
                                  std::size_t n) {
    std::vector<double> row(n, 0.0);
    for (std::size_t i = 0; i < m; ++i) {
        std::fill(row.begin(), row.end(), 0.0);
        for (std::size_t p = 0; p < k; ++p) {
            const __m256d factor = _mm256_set1_pd(a[i * k + p]);
            std::size_t j = 0;
            for (; j + 4 <= n; j += 4) {
                __m256d accumulated = _mm256_loadu_pd(row.data() + j);
                accumulated = _mm256_add_pd(
                    accumulated,
                    _mm256_mul_pd(factor, _mm256_loadu_pd(b + p * n + j)));
                _mm256_storeu_pd(row.data() + j, accumulated);
            }
            for (; j < n; ++j)
                row[j] += a[i * k + p] * b[p * n + j];
        }
        std::copy(row.begin(), row.end(), out + i * n);
    }
}
#endif // SKEIN_TENSOR_AVX2

} // namespace

bool tensor_simd_avx2_enabled() {
#if SKEIN_TENSOR_AVX2
    const char *level = std::getenv("SKEIN_SIMD_LEVEL");
    if (level && std::strcmp(level, "scalar") == 0)
        return false;
    if (level && std::strcmp(level, "avx2") == 0)
        return avx2_available();
    return avx2_available();
#else
    return false;
#endif
}

void tensor_simd_add_f32(const float *a, const float *b, float *out,
                         std::size_t count) {
#if SKEIN_TENSOR_AVX2
    add_f32(a, b, out, count);
#else
    scalar_add_f32(a, b, out, count);
#endif
}
void tensor_simd_add_f64(const double *a, const double *b, double *out,
                         std::size_t count) {
#if SKEIN_TENSOR_AVX2
    add_f64(a, b, out, count);
#else
    scalar_add_f64(a, b, out, count);
#endif
}
void tensor_simd_sub_f32(const float *a, const float *b, float *out,
                         std::size_t count) {
#if SKEIN_TENSOR_AVX2
    sub_f32(a, b, out, count);
#else
    scalar_sub_f32(a, b, out, count);
#endif
}
void tensor_simd_sub_f64(const double *a, const double *b, double *out,
                         std::size_t count) {
#if SKEIN_TENSOR_AVX2
    sub_f64(a, b, out, count);
#else
    scalar_sub_f64(a, b, out, count);
#endif
}
void tensor_simd_mul_f32(const float *a, const float *b, float *out,
                         std::size_t count) {
#if SKEIN_TENSOR_AVX2
    mul_f32(a, b, out, count);
#else
    scalar_mul_f32(a, b, out, count);
#endif
}
void tensor_simd_mul_f64(const double *a, const double *b, double *out,
                         std::size_t count) {
#if SKEIN_TENSOR_AVX2
    mul_f64(a, b, out, count);
#else
    scalar_mul_f64(a, b, out, count);
#endif
}
void tensor_simd_div_f32(const float *a, const float *b, float *out,
                         std::size_t count) {
#if SKEIN_TENSOR_AVX2
    div_f32(a, b, out, count);
#else
    scalar_div_f32(a, b, out, count);
#endif
}
void tensor_simd_div_f64(const double *a, const double *b, double *out,
                         std::size_t count) {
#if SKEIN_TENSOR_AVX2
    div_f64(a, b, out, count);
#else
    scalar_div_f64(a, b, out, count);
#endif
}
void tensor_simd_scale_f32(const float *a, float factor, float *out,
                           std::size_t count) {
#if SKEIN_TENSOR_AVX2
    scale_f32(a, factor, out, count);
#else
    scalar_scale_f32(a, factor, out, count);
#endif
}
void tensor_simd_scale_f64(const double *a, double factor, double *out,
                           std::size_t count) {
#if SKEIN_TENSOR_AVX2
    scale_f64(a, factor, out, count);
#else
    scalar_scale_f64(a, factor, out, count);
#endif
}

double tensor_simd_sum_f32(const float *a, std::size_t count) {
#if SKEIN_TENSOR_AVX2
    return sum_f32(a, count);
#else
    return scalar_sum_f32(a, count);
#endif
}
double tensor_simd_sum_f64(const double *a, std::size_t count) {
#if SKEIN_TENSOR_AVX2
    return sum_f64(a, count);
#else
    return scalar_sum_f64(a, count);
#endif
}
double tensor_simd_min_f32(const float *a, std::size_t count) {
#if SKEIN_TENSOR_AVX2
    return min_f32(a, count);
#else
    return scalar_min_f32(a, count);
#endif
}
double tensor_simd_min_f64(const double *a, std::size_t count) {
#if SKEIN_TENSOR_AVX2
    return min_f64(a, count);
#else
    return scalar_min_f64(a, count);
#endif
}
double tensor_simd_max_f32(const float *a, std::size_t count) {
#if SKEIN_TENSOR_AVX2
    return max_f32(a, count);
#else
    return scalar_max_f32(a, count);
#endif
}
double tensor_simd_max_f64(const double *a, std::size_t count) {
#if SKEIN_TENSOR_AVX2
    return max_f64(a, count);
#else
    return scalar_max_f64(a, count);
#endif
}
void tensor_simd_matmul_f32(const float *a, const float *b, float *out,
                            std::size_t m, std::size_t k, std::size_t n) {
#if SKEIN_TENSOR_AVX2
    matmul_f32(a, b, out, m, k, n);
#else
    scalar_matmul_f32(a, b, out, m, k, n);
#endif
}
void tensor_simd_matmul_f64(const double *a, const double *b, double *out,
                            std::size_t m, std::size_t k, std::size_t n) {
#if SKEIN_TENSOR_AVX2
    matmul_f64(a, b, out, m, k, n);
#else
    scalar_matmul_f64(a, b, out, m, k, n);
#endif
}
