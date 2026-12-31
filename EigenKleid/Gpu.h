// EigenKleid: the interface of a GPU backend, and the choice of the backend.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Gpu_H
#define EigenKleid_Gpu_H

#include <complex>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace EigenKleid {
namespace gpu {

// The element types on a device; double precision only when the backend supports it.
enum class Type : uint8_t { Logical, Single, ComplexSingle, Double, ComplexDouble };

inline bool isDouble(Type t) { return t == Type::Double || t == Type::ComplexDouble; }
inline bool isComplex(Type t) { return t == Type::ComplexSingle || t == Type::ComplexDouble; }
inline size_t sizeOf(Type t) {
  return t == Type::Logical ? 1 : size_t(4) * (isDouble(t) ? 2 : 1) * (isComplex(t) ? 2 : 1);
}

// Memory of a device.
struct Buffer {
  virtual ~Buffer() = default;
  // Copies the first values to the CPU, after all operations that write them are complete.
  virtual void read(void* to, size_t bytes) = 0;
};
using BufferPtr = std::shared_ptr<Buffer>;

// A sparse matrix with compressed rows in the memory of a device: the start of each row and the columns are 0-based
// int32_t values, and count is the number of stored values. A backend can keep more data in a derived class.
struct Sparse {
  Type type = Type::Double;
  int64_t rows = 0, cols = 0, count = 0;
  BufferPtr starts, columns, values;
  virtual ~Sparse() = default;
};
using SparsePtr = std::shared_ptr<Sparse>;

// One input of an elementwise operation: values with a stride for each dimension of the result, or one value.
struct Operand {
  BufferPtr buffer;
  Type type = Type::Single;
  std::vector<int64_t> stride;
  std::complex<double> value;
};

// Operations are named by text, for example "add", "sin" or "max". They start at once and complete later.
struct Backend {
  virtual ~Backend() = default;
  virtual bool available() const = 0;
  virtual std::string api() const = 0;
  virtual std::string deviceName() const = 0;
  virtual std::string computeCapability() const { return "0.0"; }  // of CUDA
  virtual bool supportsDouble() const { return false; }
  virtual size_t totalMemory() const = 0;
  virtual size_t availableMemory() const = 0;
  virtual BufferPtr upload(const void* data, size_t bytes) = 0;
  // True when the backend has the operation for these input types; "multiply" is only asked for complex products,
  // and "solve" with the type of the matrix.
  virtual bool has(const std::string& op, const std::vector<Type>& in) const = 0;
  // Computes in the precision of the result, or in the highest one of the inputs when the result is logical.
  virtual BufferPtr elementwise(const std::string& op, Type result, const std::vector<int64_t>& dims,
                                const std::vector<Operand>& in) = 0;
  // Reduces the middle dimension of a pre x n x post array; the sum of logical values can have the type Double.
  virtual BufferPtr reduce(const std::string& op, const BufferPtr& a, Type type, Type result, int64_t pre, int64_t n,
                           int64_t post) = 0;
  // The column-major product of an m x k matrix and a k x n matrix of one type.
  virtual BufferPtr multiply(const BufferPtr& a, const BufferPtr& b, Type type, int64_t m, int64_t k, int64_t n) = 0;
  // The solution x of a * x = b for an n x n matrix and an n x m matrix of one type, and an estimate of the reciprocal
  // condition number of a; null when it is not supported.
  virtual BufferPtr solve(const BufferPtr& /*a*/, const BufferPtr& /*b*/, Type /*type*/, int64_t /*n*/, int64_t /*m*/,
                          double& /*rcond*/) {
    return nullptr;
  }
  // A sparse matrix for the products, without the values that are zero when drop is true; null when it is not
  // supported.
  virtual SparsePtr sparse(const Sparse& /*a*/, bool /*drop*/) { return nullptr; }
  // The product of a sparse matrix and a column-major matrix with n columns of the same type.
  virtual BufferPtr multiply(const SparsePtr& /*a*/, const BufferPtr& /*b*/, int64_t /*n*/) { return nullptr; }
  // The product of two sparse matrices of one type, with sorted columns and without zeros.
  virtual SparsePtr multiply(const SparsePtr& /*a*/, const SparsePtr& /*b*/) { return nullptr; }
  // The sum, or the difference, of two sparse matrices of one type and size, without zeros.
  virtual SparsePtr add(const SparsePtr& /*a*/, const SparsePtr& /*b*/, bool /*subtract*/) { return nullptr; }
  virtual SparsePtr transpose(const SparsePtr& /*a*/, bool /*conjugate*/) { return nullptr; }
  // A sparse matrix as a column-major matrix with its zeros.
  virtual BufferPtr full(const SparsePtr& /*a*/) { return nullptr; }
  // The transform along the middle dimension of a complex pre x n x post array; null when it is not supported.
  virtual BufferPtr fft(const BufferPtr& a, Type type, int64_t pre, int64_t n, int64_t post, bool inverse) = 0;
  virtual void wait() = 0;
};

#ifdef EIGENKLEID_WITH_METAL
Backend* metalBackend();  // src/Metal.mm
#endif
#ifdef EIGENKLEID_WITH_CUDA
Backend* cudaBackend();  // src/Cuda.cpp
#endif

// The backend of the selected device, or null when all arrays stay on the CPU.
inline Backend* backend() {
  static Backend* const chosen = []() -> Backend* {
    std::vector<Backend*> all;
#ifdef EIGENKLEID_WITH_METAL
    all.push_back(metalBackend());
#endif
#ifdef EIGENKLEID_WITH_CUDA
    all.push_back(cudaBackend());
#endif
    for (Backend* b : all)
      if (b && b->available()) return b;
    return nullptr;
  }();
  return chosen;
}

}  // namespace gpu
}  // namespace EigenKleid

#endif
