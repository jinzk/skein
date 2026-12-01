#ifndef SKEIN_TENSOR_KERNELS_H_
#define SKEIN_TENSOR_KERNELS_H_

#include "tensor.h"

#include <cstddef>

/* Scalar reference kernels for contiguous float tensors.  The AVX2 kernels
 * in tensor_simd.cpp use these as their fallback and tests compare both
 * implementations against this single definition. */

void tensor_kernel_binary_f32(const float *a, const float *b, float *out,
                              std::size_t count, tensor_binary_kind op);
void tensor_kernel_binary_f64(const double *a, const double *b, double *out,
                              std::size_t count, tensor_binary_kind op);
void tensor_kernel_scale_f32(const float *a, float factor, float *out,
                             std::size_t count);
void tensor_kernel_scale_f64(const double *a, double factor, double *out,
                             std::size_t count);

double tensor_kernel_sum_f32(const float *a, std::size_t count);
double tensor_kernel_sum_f64(const double *a, std::size_t count);
double tensor_kernel_min_f32(const float *a, std::size_t count);
double tensor_kernel_min_f64(const double *a, std::size_t count);
double tensor_kernel_max_f32(const float *a, std::size_t count);
double tensor_kernel_max_f64(const double *a, std::size_t count);

void tensor_kernel_matmul_f32(const float *a, const float *b, float *out,
                              std::size_t m, std::size_t k, std::size_t n);
void tensor_kernel_matmul_f64(const double *a, const double *b, double *out,
                              std::size_t m, std::size_t k, std::size_t n);

#endif
