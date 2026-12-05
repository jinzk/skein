#ifndef SKEIN_TENSOR_H_
#define SKEIN_TENSOR_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/* Runtime tensor storage.  This header is intentionally independent of the
 * interpreter and builtin layers: a tensor is a plain value with a shared,
 * copy-on-write payload, similar to bytes. */

enum tensor_dtype {
    TENSOR_F32 = 0,
    TENSOR_F64,
    TENSOR_I32,
    TENSOR_I64,
    /* Append-only: existing numeric values are part of the plugin ABI. */
    TENSOR_C64,
    TENSOR_C128,
    TENSOR_I8,
    TENSOR_F16,
    TENSOR_BF16
};

const char *tensor_dtype_name(tensor_dtype dtype);
bool tensor_dtype_parse(const char *name, tensor_dtype *out);
std::size_t tensor_dtype_size(tensor_dtype dtype);
bool tensor_dtype_is_complex(tensor_dtype dtype);

/* IEEE binary16 / bfloat16 conversion helpers. */
float tensor_half_to_float(std::uint16_t value);
std::uint16_t tensor_float_to_half(float value);
float tensor_bf16_to_float(std::uint16_t value);
std::uint16_t tensor_float_to_bf16(float value);

/* Structured validation error.  `kind` is the public Skein error kind and
 * `message` is the human-readable detail. */
struct tensor_error {
    std::string kind;
    std::string message;

    void set(const char *kind_, const std::string &message_) {
        kind = kind_ ? kind_ : "tensor.error";
        message = message_;
    }
    bool failed() const { return !kind.empty(); }
};

/* Element counts are always computed with overflow checks.  Rank 0 has one
 * element; any zero dimension makes the tensor empty.  Maximum rank is 8. */
bool tensor_numel(const std::vector<std::size_t> &shape, std::size_t *out,
                  tensor_error *error);
bool tensor_strides(const std::vector<std::size_t> &shape, tensor_dtype dtype,
                    std::vector<std::size_t> *out, tensor_error *error);

struct tensor_storage {
    tensor_dtype dtype;
    std::vector<std::size_t> shape;
    std::vector<std::size_t> strides; /* element strides, row-major */
    std::size_t offset;               /* byte offset into `data` */
    std::size_t nbytes;               /* logical byte extent of `data` */
    /* uint64_t gives 8-byte alignment for every P1 dtype; element access uses
     * memcpy so view offsets do not need to be aligned. */
    std::shared_ptr<std::vector<std::uint64_t>> data;

    tensor_storage(tensor_dtype dtype_, std::vector<std::size_t> shape_);
    tensor_storage(tensor_dtype dtype_, std::vector<std::size_t> shape_,
                   std::vector<std::size_t> strides_, std::size_t offset_,
                   std::size_t nbytes_,
                   std::shared_ptr<std::vector<std::uint64_t>> data_);

    std::size_t rank() const { return shape.size(); }
    std::size_t count() const;
    std::size_t itemsize() const { return tensor_dtype_size(dtype); }
    bool is_contiguous() const;
    bool empty() const { return count() == 0; }

    const unsigned char *bytes() const;
    unsigned char *bytes();

    /* Logical row-major index -> byte offset in the shared buffer. */
    bool flat_byte_offset(std::size_t flat, std::size_t *out) const;
};

using tensor_storage_ptr = std::shared_ptr<tensor_storage>;

tensor_storage_ptr tensor_new_storage(tensor_dtype dtype,
                                      const std::vector<std::size_t> &shape,
                                      tensor_error *error);
/* `offset` is an absolute byte offset into the shared buffer. */
tensor_storage_ptr tensor_make_view(
    const tensor_storage_ptr &base, std::vector<std::size_t> shape,
    std::vector<std::size_t> strides, std::size_t offset,
    tensor_error *error);
/* Always allocates a fresh dense buffer so mutations never touch the source. */
tensor_storage_ptr tensor_contiguous_copy(const tensor_storage_ptr &src,
                                          tensor_error *error);
tensor_storage_ptr tensor_astype_copy(const tensor_storage_ptr &src,
                                      tensor_dtype dtype,
                                      tensor_error *error);

/* Shared views used by the M2 layout primitives. */
tensor_storage_ptr tensor_slice_view(const tensor_storage_ptr &base,
                                     std::size_t dim, std::size_t start,
                                     std::size_t stop, tensor_error *error);
tensor_storage_ptr tensor_transpose_view(const tensor_storage_ptr &base,
                                         tensor_error *error);
tensor_storage_ptr tensor_reshape_view(
    const tensor_storage_ptr &base, const std::vector<std::size_t> &shape,
    tensor_error *error);

/* M3 elementwise and reduction kernels. */
enum tensor_binary_kind {
    TENSOR_ADD = 0,
    TENSOR_SUB,
    TENSOR_MUL,
    TENSOR_DIV
};

enum tensor_reduction_op {
    TENSOR_SUM = 0,
    TENSOR_MEAN,
    TENSOR_MIN,
    TENSOR_MAX
};

struct tensor_number {
    bool is_int = false;
    double real = 0.0;
    std::int64_t integer = 0;
};

bool tensor_binary_op(const tensor_storage_ptr &a, const tensor_storage_ptr &b,
                      tensor_binary_kind op, tensor_storage_ptr *out,
                      tensor_error *error);
bool tensor_neg(const tensor_storage_ptr &a, tensor_storage_ptr *out,
                tensor_error *error);
bool tensor_scale(const tensor_storage_ptr &a, double factor,
                  bool factor_is_int, std::int64_t int_factor,
                  tensor_storage_ptr *out, tensor_error *error);
bool tensor_reduce(const tensor_storage_ptr &a, tensor_reduction_op op,
                   tensor_number *out, tensor_error *error);
bool tensor_matmul(const tensor_storage_ptr &a, const tensor_storage_ptr &b,
                   tensor_storage_ptr *out, tensor_error *error);
bool tensor_bmm(const tensor_storage_ptr &a, const tensor_storage_ptr &b,
                tensor_storage_ptr *out, tensor_error *error);
bool tensor_broadcast_to(const tensor_storage_ptr &src,
                         const std::vector<std::size_t> &shape,
                         tensor_storage_ptr *out, tensor_error *error);
bool tensor_concat(const std::vector<tensor_storage_ptr> &inputs,
                   std::size_t dim, tensor_storage_ptr *out,
                   tensor_error *error);
bool tensor_split(const tensor_storage_ptr &src, std::size_t dim,
                  std::size_t parts, std::vector<tensor_storage_ptr> *out,
                  tensor_error *error);
bool tensor_index_select(const tensor_storage_ptr &src,
                         const tensor_storage_ptr &indices, std::size_t dim,
                         tensor_storage_ptr *out, tensor_error *error);

/* Symmetric int8 quantization.  `values` is an i8 tensor with the source
 * shape; `scale` is f64 rank-1 (one element for per-tensor, one per index
 * along `dim` for axis quantization). */
bool tensor_quantize_symmetric(const tensor_storage_ptr &src, int bits,
                               tensor_storage_ptr *values,
                               tensor_storage_ptr *scale, tensor_error *error);
bool tensor_quantize_symmetric_axis(const tensor_storage_ptr &src,
                                    std::size_t dim, int bits,
                                    tensor_storage_ptr *values,
                                    tensor_storage_ptr *scale,
                                    tensor_error *error);

/* Dequantize i8/i32 values with a scalar (count 1) or per-axis f64 scale.
 * `dim` is ignored when the scale has exactly one element. */
bool tensor_dequantize_symmetric(const tensor_storage_ptr &values,
                                 const tensor_storage_ptr &scale, int dim,
                                 tensor_dtype dtype, tensor_storage_ptr *out,
                                 tensor_error *error);

/* im2col layout: [N, C, H, W] -> [N, C*KH*KW, out_h*out_w]. */
bool tensor_unfold2d(const tensor_storage_ptr &src, std::size_t kernel_h,
                     std::size_t kernel_w, std::size_t stride_h,
                     std::size_t stride_w, std::size_t padding,
                     std::size_t dilation, tensor_storage_ptr *out,
                     tensor_error *error);

/* Fused i8 x i8 matmul with per-axis scale and optional bias, producing
 * f32/f64 directly: out[i,j] = (a @ b)[i,j] * scale[j or i] + bias[j or i]. */
bool tensor_matmul_i8_scaled(const tensor_storage_ptr &a,
                             const tensor_storage_ptr &b,
                             const tensor_storage_ptr &scale, int dim,
                             const tensor_storage_ptr &bias,
                             tensor_dtype dtype, tensor_storage_ptr *out,
                             tensor_error *error);

double tensor_read_double(const tensor_storage &storage, std::size_t flat);
/* Complex element access.  Real dtypes read as (value, 0). */
bool tensor_read_pair(const tensor_storage &storage, std::size_t flat,
                      double *real, double *imag);
/* Writes one logical element.  Complex dtypes require write_pair; the scalar
 * helpers write the real component and zero the imaginary component. */
bool tensor_write_double(tensor_storage &storage, std::size_t flat, double value,
                         tensor_error *error);
bool tensor_write_pair(tensor_storage &storage, std::size_t flat, double real,
                       double imag, tensor_error *error);
/* Exact integer write path; float dtypes convert through double. */
bool tensor_write_int64(tensor_storage &storage, std::size_t flat,
                        std::int64_t value, tensor_error *error);
/* Creates a complex tensor from same-shape real parts. */
bool tensor_from_parts(const tensor_storage_ptr &real,
                       const tensor_storage_ptr &imag,
                       tensor_storage_ptr *out, tensor_error *error);
/* Complex/real component extraction; the result is always dense. */
bool tensor_real_part(const tensor_storage_ptr &src, tensor_storage_ptr *out,
                      tensor_error *error);
bool tensor_imag_part(const tensor_storage_ptr &src, tensor_storage_ptr *out,
                      tensor_error *error);
bool tensor_conj(const tensor_storage_ptr &src, tensor_storage_ptr *out,
                 tensor_error *error);

/* Raw element comparison, independent of stride layout. */
bool tensor_equal(const tensor_storage &a, const tensor_storage &b);
/* Floating-point approximate equality; integer dtypes compare exactly. */
bool tensor_all_close(const tensor_storage &a, const tensor_storage &b,
                      double rtol, double atol);
std::string tensor_to_string(const tensor_storage &storage);

#endif
