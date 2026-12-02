#include "skein_tensor_plugin.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {

skein_tensor_status fail(skein_tensor_error *error, const char *kind,
                         const char *message) {
    if (error) {
        error->kind = kind;
        error->message = message;
    }
    return SKEIN_TENSOR_ERROR;
}

skein_tensor_status scale2(const skein_tensor_api *api,
                           const skein_tensor *const *inputs,
                           size_t input_count,
                           const skein_tensor_options *options,
                           skein_tensor **outputs, size_t output_count,
                           void *user_data, skein_tensor_error *error) {
    (void)options;
    (void)user_data;
    if (input_count != 1 || output_count != 1)
        return fail(error, "tensor.op_arity", "scale2 expects one output");
    if (!inputs || !inputs[0] || !outputs)
        return fail(error, "tensor.op_invalid", "scale2 received a null tensor");
    if (api->dtype(inputs[0]) != SKEIN_TENSOR_F64)
        return fail(error, "tensor.dtype_mismatch",
                    "test.scale2 only supports f64");

    const std::int64_t *shape = api->shape(inputs[0]);
    const std::size_t rank = api->rank(inputs[0]);
    skein_tensor *out =
        api->create(SKEIN_TENSOR_F64, rank, shape, error);
    if (!out)
        return SKEIN_TENSOR_ERROR;

    const double *source =
        static_cast<const double *>(api->data(inputs[0]));
    double *target = static_cast<double *>(api->mutable_data(out));
    if (!source || !target) {
        api->release(out);
        return fail(error, "tensor.op_invalid", "scale2 received null data");
    }

    std::size_t count = 1;
    for (std::size_t i = 0; i < rank; ++i)
        count *= static_cast<std::size_t>(shape[i]);
    for (std::size_t i = 0; i < count; ++i)
        target[i] = source[i] * 2.0;

    outputs[0] = out;
    return SKEIN_TENSOR_OK;
}

const skein_tensor_op g_ops[] = {
    {
        "test.scale2",
        1,
        SKEIN_TENSOR_OP_DETERMINISTIC,
        1,
        1,
        scale2,
        nullptr,
    },
};

skein_tensor_status plugin_init(const skein_tensor_api *api,
                                skein_tensor_error *error) {
    if (!api || api->abi_version != SKEIN_TENSOR_PLUGIN_ABI_VERSION) {
        return fail(error, "tensor.abi_mismatch",
                    "test tensor plugin requires ABI v1");
    }
    return SKEIN_TENSOR_OK;
}

void plugin_fini() {}

const skein_tensor_plugin g_plugin = {
    SKEIN_TENSOR_PLUGIN_ABI_VERSION,
    sizeof(skein_tensor_plugin),
    "test.tensor",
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
