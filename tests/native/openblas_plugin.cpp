#include "skein_tensor_plugin.h"

#include <cblas.h>

#include <cstddef>
#include <cstdint>
#include <limits>

namespace {

skein_tensor_status fail(skein_tensor_error *error, const char *kind,
                         const char *message) {
    if (error) {
        error->kind = kind;
        error->message = message;
    }
    return SKEIN_TENSOR_ERROR;
}

bool matrix_info(const skein_tensor_api *api, const skein_tensor *tensor,
                 int dtype, std::size_t *rows, std::size_t *cols,
                 const void **data, skein_tensor_error *error) {
    if (api->rank(tensor) != 2)
        return false;
    if (api->dtype(tensor) != dtype)
        return false;
    const std::int64_t *shape = api->shape(tensor);
    const std::int64_t *strides = api->strides(tensor);
    if (!shape || !strides)
        return false;
    if (shape[0] < 0 || shape[1] < 0 ||
        strides[0] != shape[1] || strides[1] != 1)
        return false;
    *rows = static_cast<std::size_t>(shape[0]);
    *cols = static_cast<std::size_t>(shape[1]);
    *data = api->data(tensor);
    if (!*data)
        return false;
    (void)error;
    return true;
}

template <typename T>
skein_tensor_status matmul_impl(const skein_tensor_api *api,
                                const skein_tensor *const *inputs,
                                size_t input_count,
                                const skein_tensor_options *options,
                                skein_tensor **outputs, size_t output_count,
                                int dtype, skein_tensor_error *error) {
    (void)options;
    if (input_count != 2 || output_count != 1)
        return fail(error, "tensor.op_arity",
                    "openblas.matmul expects two inputs and one output");
    if (!inputs || !inputs[0] || !inputs[1] || !outputs)
        return fail(error, "tensor.op_invalid",
                    "openblas.matmul received a null tensor");

    std::size_t m = 0, k = 0, k2 = 0, n = 0;
    const void *left = nullptr;
    const void *right = nullptr;
    if (!matrix_info(api, inputs[0], dtype, &m, &k, &left, error) ||
        !matrix_info(api, inputs[1], dtype, &k2, &n, &right, error))
        return fail(error, "tensor.not_contiguous",
                    "openblas.matmul requires contiguous rank-2 tensors");
    if (k != k2)
        return fail(error, "tensor.shape_mismatch",
                    "openblas.matmul inner dimensions do not match");
    if (m > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        n > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        k > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return fail(error, "tensor.overflow",
                    "openblas.matmul dimensions exceed CBLAS limits");

    const std::int64_t shape[2] = {
        static_cast<std::int64_t>(m), static_cast<std::int64_t>(n)};
    skein_tensor *result = api->create(dtype, 2, shape, error);
    if (!result)
        return SKEIN_TENSOR_ERROR;
    T *out = static_cast<T *>(api->mutable_data(result));
    if (!out) {
        api->release(result);
        return fail(error, "tensor.op_invalid",
                    "openblas.matmul cannot access output data");
    }

    cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                static_cast<int>(m), static_cast<int>(n),
                static_cast<int>(k), 1.0, static_cast<const double *>(left),
                static_cast<int>(k), static_cast<const double *>(right),
                static_cast<int>(n), 0.0, static_cast<double *>(out),
                static_cast<int>(n));
    outputs[0] = result;
    return SKEIN_TENSOR_OK;
}

skein_tensor_status matmul_f64(const skein_tensor_api *api,
                               const skein_tensor *const *inputs,
                               size_t input_count,
                               const skein_tensor_options *options,
                               skein_tensor **outputs, size_t output_count,
                               void *user_data, skein_tensor_error *error) {
    (void)user_data;
    return matmul_impl<double>(api, inputs, input_count, options, outputs,
                               output_count, SKEIN_TENSOR_F64, error);
}

skein_tensor_status matmul_f32(const skein_tensor_api *api,
                               const skein_tensor *const *inputs,
                               size_t input_count,
                               const skein_tensor_options *options,
                               skein_tensor **outputs, size_t output_count,
                               void *user_data, skein_tensor_error *error) {
    (void)options;
    (void)user_data;
    if (input_count != 2 || output_count != 1)
        return fail(error, "tensor.op_arity",
                    "openblas.matmul_f32 expects two inputs and one output");
    if (!inputs || !inputs[0] || !inputs[1] || !outputs)
        return fail(error, "tensor.op_invalid",
                    "openblas.matmul_f32 received a null tensor");

    std::size_t m = 0, k = 0, k2 = 0, n = 0;
    const void *left = nullptr;
    const void *right = nullptr;
    if (!matrix_info(api, inputs[0], SKEIN_TENSOR_F32, &m, &k, &left, error) ||
        !matrix_info(api, inputs[1], SKEIN_TENSOR_F32, &k2, &n, &right,
                     error))
        return fail(error, "tensor.not_contiguous",
                    "openblas.matmul_f32 requires contiguous rank-2 tensors");
    if (k != k2)
        return fail(error, "tensor.shape_mismatch",
                    "openblas.matmul_f32 inner dimensions do not match");
    if (m > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        n > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        k > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return fail(error, "tensor.overflow",
                    "openblas.matmul_f32 dimensions exceed CBLAS limits");

    const std::int64_t shape[2] = {
        static_cast<std::int64_t>(m), static_cast<std::int64_t>(n)};
    skein_tensor *result = api->create(SKEIN_TENSOR_F32, 2, shape, error);
    if (!result)
        return SKEIN_TENSOR_ERROR;
    float *out = static_cast<float *>(api->mutable_data(result));
    if (!out) {
        api->release(result);
        return fail(error, "tensor.op_invalid",
                    "openblas.matmul_f32 cannot access output data");
    }

    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                static_cast<int>(m), static_cast<int>(n),
                static_cast<int>(k), 1.0f,
                static_cast<const float *>(left), static_cast<int>(k),
                static_cast<const float *>(right), static_cast<int>(n), 0.0f,
                out, static_cast<int>(n));
    outputs[0] = result;
    return SKEIN_TENSOR_OK;
}

const skein_tensor_op g_ops[] = {
    {"openblas.matmul", 1, SKEIN_TENSOR_OP_DETERMINISTIC, 2, 1, matmul_f64,
     nullptr},
    {"openblas.matmul_f32", 1, SKEIN_TENSOR_OP_DETERMINISTIC, 2, 1,
     matmul_f32, nullptr},
};

skein_tensor_status plugin_init(const skein_tensor_api *api,
                                skein_tensor_error *error) {
    if (!api || api->abi_version != SKEIN_TENSOR_PLUGIN_ABI_VERSION)
        return fail(error, "tensor.abi_mismatch",
                    "OpenBLAS plugin requires tensor ABI v1");
    return SKEIN_TENSOR_OK;
}

void plugin_fini() {}

const skein_tensor_plugin g_plugin = {
    SKEIN_TENSOR_PLUGIN_ABI_VERSION,
    sizeof(skein_tensor_plugin),
    "openblas.test",
    g_ops,
    sizeof(g_ops) / sizeof(g_ops[0]),
    plugin_init,
    plugin_fini,
};

} // namespace

extern "C" SKEIN_TENSOR_PLUGIN_EXPORT const skein_tensor_plugin *
skein_tensor_plugin_descriptor(void) {
    return &g_plugin;
}
