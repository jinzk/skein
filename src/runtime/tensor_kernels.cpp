#include "tensor_kernels.h"

#include <algorithm>
#include <cmath>
#include <vector>

void tensor_kernel_binary_f32(const float *a, const float *b, float *out,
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

void tensor_kernel_binary_f64(const double *a, const double *b, double *out,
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

void tensor_kernel_scale_f32(const float *a, float factor, float *out,
                             std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] * factor;
}

void tensor_kernel_scale_f64(const double *a, double factor, double *out,
                             std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        out[i] = a[i] * factor;
}

double tensor_kernel_sum_f32(const float *a, std::size_t count) {
    double sum = 0.0;
    for (std::size_t i = 0; i < count; ++i)
        sum += (double)a[i];
    return sum;
}

double tensor_kernel_sum_f64(const double *a, std::size_t count) {
    double sum = 0.0;
    for (std::size_t i = 0; i < count; ++i)
        sum += a[i];
    return sum;
}

double tensor_kernel_min_f32(const float *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    double result = (double)a[0];
    for (std::size_t i = 1; i < count; ++i)
        result = std::fmin(result, (double)a[i]);
    return result;
}

double tensor_kernel_min_f64(const double *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    double result = a[0];
    for (std::size_t i = 1; i < count; ++i)
        result = std::fmin(result, a[i]);
    return result;
}

double tensor_kernel_max_f32(const float *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    double result = (double)a[0];
    for (std::size_t i = 1; i < count; ++i)
        result = std::fmax(result, (double)a[i]);
    return result;
}

double tensor_kernel_max_f64(const double *a, std::size_t count) {
    if (count == 0)
        return 0.0;
    double result = a[0];
    for (std::size_t i = 1; i < count; ++i)
        result = std::fmax(result, a[i]);
    return result;
}

void tensor_kernel_matmul_f32(const float *a, const float *b, float *out,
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

void tensor_kernel_matmul_f64(const double *a, const double *b, double *out,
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
