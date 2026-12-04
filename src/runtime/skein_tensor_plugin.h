#ifndef SKEIN_TENSOR_PLUGIN_H
#define SKEIN_TENSOR_PLUGIN_H

/*
 * Tensor extension plugin ABI, version 1.
 *
 * This ABI is intentionally independent of skein_module / skein_api.  A
 * plugin receives opaque skein_tensor handles and accesses them only through
 * the host-provided function table.  It must not link against interpreter
 * symbols or depend on the C++ tensor_storage layout.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SKEIN_TENSOR_PLUGIN_ABI_VERSION 1

#if defined(_WIN32)
#define SKEIN_TENSOR_PLUGIN_EXPORT __declspec(dllexport)
#else
#define SKEIN_TENSOR_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

typedef struct skein_tensor skein_tensor;

typedef enum skein_tensor_dtype {
    SKEIN_TENSOR_F32 = 0,
    SKEIN_TENSOR_F64 = 1,
    SKEIN_TENSOR_I32 = 2,
    SKEIN_TENSOR_I64 = 3,
    /* Interleaved [real, imag] pairs.  Appended for ABI compatibility. */
    SKEIN_TENSOR_C64 = 4,
    SKEIN_TENSOR_C128 = 5
} skein_tensor_dtype;

typedef enum skein_tensor_status {
    SKEIN_TENSOR_OK = 0,
    SKEIN_TENSOR_ERROR = 1
} skein_tensor_status;

typedef struct skein_tensor_error {
    const char *kind;
    const char *message;
} skein_tensor_error;

typedef struct skein_tensor_options {
    uint32_t size;
    bool deterministic;
    bool allow_inplace;
} skein_tensor_options;

/*
 * Host tensor access.
 *
 * Inputs are borrowed for the duration of the call.  A plugin that keeps a
 * handle beyond the call must call retain() and release() exactly once for
 * that extra reference.  Outputs created with create() are transferred to the
 * host when the op returns.
 *
 * data() is read-only.  mutable_data() is intended for outputs or explicitly
 * in-place tensors and must not be used to mutate borrowed inputs.
 */
typedef struct skein_tensor_api {
    uint32_t abi_version;
    size_t size;

    int (*dtype)(const skein_tensor *tensor);
    size_t (*rank)(const skein_tensor *tensor);
    const int64_t *(*shape)(const skein_tensor *tensor);
    const int64_t *(*strides)(const skein_tensor *tensor);

    const void *(*data)(const skein_tensor *tensor);
    void *(*mutable_data)(skein_tensor *tensor);

    /* Creates a dense tensor with one reference owned by the caller. */
    skein_tensor *(*create)(int dtype, size_t rank, const int64_t *shape,
                            skein_tensor_error *error);
    skein_tensor *(*retain)(const skein_tensor *tensor);
    void (*release)(skein_tensor *tensor);

    void (*set_error)(skein_tensor_error *error, const char *kind,
                      const char *message);
} skein_tensor_api;

typedef enum skein_tensor_op_flags {
    SKEIN_TENSOR_OP_DETERMINISTIC = 1U << 0,
    SKEIN_TENSOR_OP_THREAD_SAFE = 1U << 1,
    SKEIN_TENSOR_OP_IN_PLACE = 1U << 2
} skein_tensor_op_flags;

typedef skein_tensor_status (*skein_tensor_op_fn)(
    const skein_tensor_api *api,
    const skein_tensor *const *inputs,
    size_t input_count,
    const skein_tensor_options *options,
    skein_tensor **outputs,
    size_t output_count,
    void *user_data,
    skein_tensor_error *error);

typedef struct skein_tensor_op {
    const char *name;
    uint32_t version;
    uint32_t flags;
    size_t input_count;
    size_t output_count;
    skein_tensor_op_fn call;
    void *user_data;
} skein_tensor_op;

typedef skein_tensor_status (*skein_tensor_plugin_init_fn)(
    const skein_tensor_api *api,
    skein_tensor_error *error);

typedef struct skein_tensor_plugin {
    uint32_t abi_version;
    size_t size;
    const char *name;
    const skein_tensor_op *ops;
    size_t op_count;
    skein_tensor_plugin_init_fn init;
    void (*fini)(void);
} skein_tensor_plugin;

/* Dynamic plugins export exactly this symbol. */
SKEIN_TENSOR_PLUGIN_EXPORT const skein_tensor_plugin *
skein_tensor_plugin_descriptor(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif
