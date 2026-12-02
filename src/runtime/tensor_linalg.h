#ifndef SKEIN_TENSOR_LINALG_H_
#define SKEIN_TENSOR_LINALG_H_

#include "tensor.h"

#include <cstddef>
#include <vector>

/* Internal LU workspace used by std._linalg.  The packed data is row-major:
 * L below the diagonal and U on/above the diagonal. */
struct tensor_lu {
    tensor_dtype dtype = TENSOR_F64;
    std::size_t n = 0;
    std::vector<double> data;
    std::vector<std::size_t> pivots;
    double sign = 1.0;
    bool singular = false;
};

bool tensor_lu_factor(const tensor_storage_ptr &src, tensor_lu *out,
                      tensor_error *error);
bool tensor_lu_det(const tensor_lu &factor, double *out, tensor_error *error);
bool tensor_lu_solve(const tensor_lu &factor, const tensor_storage_ptr &rhs,
                     tensor_storage_ptr *out, tensor_error *error);
bool tensor_lu_inverse(const tensor_lu &factor, tensor_storage_ptr *out,
                       tensor_error *error);
bool tensor_identity(tensor_dtype dtype, std::size_t n,
                     tensor_storage_ptr *out, tensor_error *error);
bool tensor_diag(const tensor_storage_ptr &vector, tensor_storage_ptr *out,
                 tensor_error *error);

#endif
