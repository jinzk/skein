#include "tensor.h"

#include <cmath>
#include <cstring>
#include <limits>

namespace {

constexpr std::size_t kMaxTensorRank = 8;

bool mul_overflow(std::size_t a, std::size_t b, std::size_t *out) {
    if (a != 0 && b > std::numeric_limits<std::size_t>::max() / a)
        return true;
    if (out)
        *out = a * b;
    return false;
}

bool add_overflow(std::size_t a, std::size_t b, std::size_t *out) {
    if (a > std::numeric_limits<std::size_t>::max() - b)
        return true;
    if (out)
        *out = a + b;
    return false;
}

void fail(tensor_error *error, const char *kind, const std::string &message) {
    if (error)
        error->set(kind, message);
}

} // namespace

const char *tensor_dtype_name(tensor_dtype dtype) {
    switch (dtype) {
        case TENSOR_F32: return "f32";
        case TENSOR_F64: return "f64";
        case TENSOR_I32: return "i32";
        case TENSOR_I64: return "i64";
    }
    return "unknown";
}

bool tensor_dtype_parse(const char *name, tensor_dtype *out) {
    if (!name)
        return false;
    if (std::strcmp(name, "f32") == 0) {
        if (out) *out = TENSOR_F32;
        return true;
    }
    if (std::strcmp(name, "f64") == 0) {
        if (out) *out = TENSOR_F64;
        return true;
    }
    if (std::strcmp(name, "i32") == 0) {
        if (out) *out = TENSOR_I32;
        return true;
    }
    if (std::strcmp(name, "i64") == 0) {
        if (out) *out = TENSOR_I64;
        return true;
    }
    return false;
}

std::size_t tensor_dtype_size(tensor_dtype dtype) {
    switch (dtype) {
        case TENSOR_F32:
        case TENSOR_I32:
            return 4;
        case TENSOR_F64:
        case TENSOR_I64:
            return 8;
    }
    return 0;
}

bool tensor_numel(const std::vector<std::size_t> &shape, std::size_t *out,
                  tensor_error *error) {
    if (shape.size() > kMaxTensorRank) {
        fail(error, "tensor.rank", "tensor rank exceeds 8");
        return false;
    }
    std::size_t count = 1;
    for (std::size_t dim : shape) {
        if (mul_overflow(count, dim, &count)) {
            fail(error, "tensor.shape", "shape product overflows address space");
            return false;
        }
    }
    if (out)
        *out = count;
    return true;
}

bool tensor_strides(const std::vector<std::size_t> &shape, tensor_dtype dtype,
                    std::vector<std::size_t> *out, tensor_error *error) {
    std::size_t count = 0;
    if (!tensor_numel(shape, &count, error))
        return false;
    const std::size_t itemsize = tensor_dtype_size(dtype);
    if (itemsize == 0) {
        fail(error, "tensor.unsupported_dtype", "unsupported tensor dtype");
        return false;
    }
    if (mul_overflow(count, itemsize, nullptr)) {
        fail(error, "tensor.shape", "tensor byte size overflows address space");
        return false;
    }

    std::vector<std::size_t> result(shape.size(), 1);
    std::size_t stride = 1;
    for (std::size_t i = shape.size(); i-- > 0;) {
        result[i] = stride;
        if (i > 0) {
            if (shape[i] == 0) {
                stride = 0;
            } else if (mul_overflow(stride, shape[i], &stride)) {
                fail(error, "tensor.shape",
                     "tensor stride overflows address space");
                return false;
            }
        }
    }
    if (out)
        *out = std::move(result);
    return true;
}

tensor_storage::tensor_storage(tensor_dtype dtype_,
                               std::vector<std::size_t> shape_)
    : dtype(dtype_), shape(std::move(shape_)), offset(0), nbytes(0) {
    tensor_error error;
    if (!tensor_strides(shape, dtype, &strides, &error)) {
        strides.assign(shape.size(), 0);
        return;
    }
    std::size_t count = 0;
    if (!tensor_numel(shape, &count, nullptr))
        return;
    if (mul_overflow(count, itemsize(), &nbytes))
        return;
    const std::size_t words = nbytes / 8 + (nbytes % 8 != 0 ? 1 : 0);
    data = std::make_shared<std::vector<std::uint64_t>>(words, 0);
}

tensor_storage::tensor_storage(tensor_dtype dtype_,
                               std::vector<std::size_t> shape_,
                               std::vector<std::size_t> strides_,
                               std::size_t offset_, std::size_t nbytes_,
                               std::shared_ptr<std::vector<std::uint64_t>> data_)
    : dtype(dtype_), shape(std::move(shape_)), strides(std::move(strides_)),
      offset(offset_), nbytes(nbytes_), data(std::move(data_)) {}

std::size_t tensor_storage::count() const {
    std::size_t result = 0;
    if (!tensor_numel(shape, &result, nullptr))
        return 0;
    return result;
}

bool tensor_storage::is_contiguous() const {
    if (rank() == 0)
        return true;
    std::vector<std::size_t> dense;
    tensor_error error;
    if (!tensor_strides(shape, dtype, &dense, &error))
        return false;
    return strides == dense && offset == 0;
}

const unsigned char *tensor_storage::bytes() const {
    return data ? reinterpret_cast<const unsigned char *>(data->data())
                : nullptr;
}

unsigned char *tensor_storage::bytes() {
    return data ? reinterpret_cast<unsigned char *>(data->data()) : nullptr;
}

bool tensor_storage::flat_byte_offset(std::size_t flat,
                                      std::size_t *out) const {
    if (flat >= count())
        return false;
    std::size_t byte_offset = offset;
    for (std::size_t i = shape.size(); i-- > 0;) {
        const std::size_t index = flat % shape[i];
        flat /= shape[i];
        std::size_t delta = 0;
        if (index != 0 &&
            (mul_overflow(index, strides[i], &delta) ||
             mul_overflow(delta, itemsize(), &delta) ||
             add_overflow(byte_offset, delta, &byte_offset)))
            return false;
    }
    if (out)
        *out = byte_offset;
    return true;
}

tensor_storage_ptr tensor_new_storage(tensor_dtype dtype,
                                      const std::vector<std::size_t> &shape,
                                      tensor_error *error) {
    if (!tensor_strides(shape, dtype, nullptr, error))
        return nullptr;
    return std::make_shared<tensor_storage>(dtype, shape);
}

tensor_storage_ptr tensor_make_view(
    const tensor_storage_ptr &base, std::vector<std::size_t> shape,
    std::vector<std::size_t> strides, std::size_t offset,
    tensor_error *error) {
    if (!base) {
        fail(error, "tensor.shape", "cannot make a view of an empty tensor");
        return nullptr;
    }
    if (shape.size() > kMaxTensorRank || strides.size() != shape.size()) {
        fail(error, "tensor.rank", "invalid view rank or stride length");
        return nullptr;
    }
    std::size_t count = 0;
    if (!tensor_numel(shape, &count, error))
        return nullptr;

    const std::size_t itemsize = tensor_dtype_size(base->dtype);
    std::size_t span = 0;
    for (std::size_t i = 0; i < shape.size(); ++i) {
        if (shape[i] == 0)
            continue;
        std::size_t delta = 0;
        if (mul_overflow(shape[i] - 1, strides[i], &delta) ||
            mul_overflow(delta, itemsize, &delta)) {
            fail(error, "tensor.shape", "view stride overflows address space");
            return nullptr;
        }
        if (add_overflow(span, delta, &span)) {
            fail(error, "tensor.shape", "view span overflows address space");
            return nullptr;
        }
    }
    std::size_t end = 0;
    if (add_overflow(offset, span, &end) ||
        (count != 0 && add_overflow(end, itemsize, &end)) ||
        end > base->nbytes) {
        fail(error, "tensor.index", "view extends beyond tensor storage");
        return nullptr;
    }

    return std::make_shared<tensor_storage>(
        base->dtype, std::move(shape), std::move(strides), offset, base->nbytes,
        base->data);
}

tensor_storage_ptr tensor_contiguous_copy(const tensor_storage_ptr &src,
                                          tensor_error *error) {
    if (!src) {
        fail(error, "tensor.shape", "cannot copy an empty tensor");
        return nullptr;
    }
    tensor_storage_ptr dst = tensor_new_storage(src->dtype, src->shape, error);
    if (!dst)
        return nullptr;
    const std::size_t itemsize = src->itemsize();
    const std::size_t count = src->count();
    for (std::size_t i = 0; i < count; ++i) {
        std::size_t from = 0;
        if (!src->flat_byte_offset(i, &from)) {
            fail(error, "tensor.index", "invalid tensor index during copy");
            return nullptr;
        }
        std::memcpy(dst->bytes() + i * itemsize, src->bytes() + from,
                    itemsize);
    }
    return dst;
}

double tensor_read_double(const tensor_storage &storage, std::size_t flat) {
    std::size_t byte_offset = 0;
    if (!storage.flat_byte_offset(flat, &byte_offset))
        return 0.0;
    const unsigned char *p = storage.bytes() + byte_offset;
    switch (storage.dtype) {
        case TENSOR_F32: {
            float value = 0.0f;
            std::memcpy(&value, p, sizeof(value));
            return static_cast<double>(value);
        }
        case TENSOR_F64: {
            double value = 0.0;
            std::memcpy(&value, p, sizeof(value));
            return value;
        }
        case TENSOR_I32: {
            std::int32_t value = 0;
            std::memcpy(&value, p, sizeof(value));
            return static_cast<double>(value);
        }
        case TENSOR_I64: {
            std::int64_t value = 0;
            std::memcpy(&value, p, sizeof(value));
            return static_cast<double>(value);
        }
    }
    return 0.0;
}

bool tensor_write_double(tensor_storage &storage, std::size_t flat,
                         double value, tensor_error *error) {
    std::size_t byte_offset = 0;
    if (!storage.flat_byte_offset(flat, &byte_offset)) {
        fail(error, "tensor.index", "tensor index out of range");
        return false;
    }
    unsigned char *p = storage.bytes() + byte_offset;
    switch (storage.dtype) {
        case TENSOR_F32: {
            float converted = static_cast<float>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
        case TENSOR_F64: {
            std::memcpy(p, &value, sizeof(value));
            return true;
        }
        case TENSOR_I32: {
            if (!std::isfinite(value) ||
                value < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
                value > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
                fail(error, "tensor.overflow", "value does not fit i32");
                return false;
            }
            std::int32_t converted = static_cast<std::int32_t>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
        case TENSOR_I64: {
            const double limit = std::ldexp(1.0, 63);
            if (!std::isfinite(value) || value < -limit || value >= limit) {
                fail(error, "tensor.overflow", "value does not fit i64");
                return false;
            }
            std::int64_t converted = static_cast<std::int64_t>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
    }
    fail(error, "tensor.unsupported_dtype", "unsupported tensor dtype");
    return false;
}

bool tensor_write_int64(tensor_storage &storage, std::size_t flat,
                        std::int64_t value, tensor_error *error) {
    std::size_t byte_offset = 0;
    if (!storage.flat_byte_offset(flat, &byte_offset)) {
        fail(error, "tensor.index", "tensor index out of range");
        return false;
    }
    unsigned char *p = storage.bytes() + byte_offset;
    switch (storage.dtype) {
        case TENSOR_I32: {
            if (value < std::numeric_limits<std::int32_t>::min() ||
                value > std::numeric_limits<std::int32_t>::max()) {
                fail(error, "tensor.overflow", "value does not fit i32");
                return false;
            }
            std::int32_t converted = static_cast<std::int32_t>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
        case TENSOR_I64:
            std::memcpy(p, &value, sizeof(value));
            return true;
        case TENSOR_F32: {
            float converted = static_cast<float>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
        case TENSOR_F64: {
            double converted = static_cast<double>(value);
            std::memcpy(p, &converted, sizeof(converted));
            return true;
        }
    }
    fail(error, "tensor.unsupported_dtype", "unsupported tensor dtype");
    return false;
}

bool tensor_equal(const tensor_storage &a, const tensor_storage &b) {
    if (a.dtype != b.dtype || a.shape != b.shape)
        return false;
    const std::size_t count = a.count();
    for (std::size_t i = 0; i < count; ++i) {
        std::size_t left = 0;
        std::size_t right = 0;
        if (!a.flat_byte_offset(i, &left) || !b.flat_byte_offset(i, &right))
            return false;
        const unsigned char *p = a.bytes() + left;
        const unsigned char *q = b.bytes() + right;
        switch (a.dtype) {
            case TENSOR_F32: {
                float x = 0.0f;
                float y = 0.0f;
                std::memcpy(&x, p, sizeof(x));
                std::memcpy(&y, q, sizeof(y));
                if (!(x == y))
                    return false;
                break;
            }
            case TENSOR_F64: {
                double x = 0.0;
                double y = 0.0;
                std::memcpy(&x, p, sizeof(x));
                std::memcpy(&y, q, sizeof(y));
                if (!(x == y))
                    return false;
                break;
            }
            case TENSOR_I32: {
                std::int32_t x = 0;
                std::int32_t y = 0;
                std::memcpy(&x, p, sizeof(x));
                std::memcpy(&y, q, sizeof(y));
                if (x != y)
                    return false;
                break;
            }
            case TENSOR_I64: {
                std::int64_t x = 0;
                std::int64_t y = 0;
                std::memcpy(&x, p, sizeof(x));
                std::memcpy(&y, q, sizeof(y));
                if (x != y)
                    return false;
                break;
            }
        }
    }
    return true;
}

std::string tensor_to_string(const tensor_storage &storage) {
    std::string out = "<tensor: ";
    out += tensor_dtype_name(storage.dtype);
    out += ", shape=[";
    for (std::size_t i = 0; i < storage.shape.size(); ++i) {
        if (i)
            out += ", ";
        out += std::to_string(storage.shape[i]);
    }
    out += "]>";
    return out;
}
