// EigenKleid: the CUDA backend for single and double precision arrays on NVIDIA GPUs.
// SPDX-License-Identifier: MPL-2.0
#include "EigenKleid/Gpu.h"
#include "EigenKleid/Ops.h"

#include <cuda.h>
#include <cublas_v2.h>
#include <cufft.h>
#include <cusolverDn.h>
#include <cusparse.h>
#include <nvrtc.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <algorithm>
#include <climits>
#include <list>
#include <map>
#include <mutex>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define EIGENKLEID_CUDA_ASAN
#endif
#elif defined(__SANITIZE_ADDRESS__)
#define EIGENKLEID_CUDA_ASAN
#endif
#ifdef EIGENKLEID_CUDA_ASAN
// The driver maps memory in the address range that the sanitizer protects, and keeps memory until the end. Only
// allocations with a frame in the driver library are not reported as leaks.
extern "C" const char* __asan_default_options() { return "protect_shadow_gap=0"; }
extern "C" const char* __lsan_default_options() { return "print_suppressions=0"; }
extern "C" const char* __lsan_default_suppressions() { return "leak:libcuda.so\n"; }
#endif

namespace EigenKleid {
namespace gpu {
namespace {

using internal::raise;

constexpr int64_t kChunk = 256;          // values that one thread reduces
constexpr int64_t kBlock = 256;          // threads in a block
constexpr size_t kPlans = 16;            // transforms with a kept plan
constexpr int64_t kProducts = 20000000;  // of two values in one part of a product of sparse matrices

// Operators for real (T) and complex (Z) values. T is the type of the computation: float or double.
const char* const kPrelude = R"CUDA(
typedef unsigned char uchar;
typedef unsigned long long ulong;
template <typename S> struct alignas(2 * sizeof(S)) Complex { S x, y; };
typedef Complex<float> CF;
typedef Complex<double> CD;
typedef Complex<T> Z;
#define FN __device__ __forceinline__
FN Z cx(T x, T y) { Z z; z.x = x; z.y = y; return z; }
FN T load(uchar x) { return T(x); }
FN T load(float x) { return T(x); }
FN T load(double x) { return T(x); }
template <typename S> FN Z load(Complex<S> z) { return cx(T(z.x), T(z.y)); }
FN void store(uchar& r, bool x) { r = x; }
FN void store(uchar& r, T x) { r = x != 0; }
FN void store(T& r, T x) { r = x; }
FN void store(Z& r, Z x) { r = x; }
FN void narrow(uchar& r, CD x) { r = uchar(x.x); }
FN void narrow(float& r, CD x) { r = float(x.x); }
FN void narrow(double& r, CD x) { r = x.x; }
template <typename S> FN void narrow(Complex<S>& r, CD x) { r.x = S(x.x); r.y = S(x.y); }
FN T op_id(T x) { return x; }
FN Z op_id(Z x) { return x; }
FN T op_neg(T x) { return -x; }
FN Z op_neg(Z x) { return cx(-x.x, -x.y); }
FN T op_conj(T x) { return x; }
FN Z op_conj(Z x) { return cx(x.x, -x.y); }
FN T op_real(T x) { return x; }
FN T op_real(Z x) { return x.x; }
FN T op_imag(T) { return 0; }
FN T op_imag(Z x) { return x.y; }
FN T op_abs(T x) { return fabs(x); }
FN T op_abs(Z x) { return hypot(x.x, x.y); }
FN T op_angle(T x) { return isnan(x) ? x : signbit(x) ? T(3.14159265358979323846) : T(0); }
FN T op_angle(Z x) { return atan2(x.y, x.x); }
FN T op_exp(T x) { return exp(x); }
FN Z op_exp(Z x) {
  T e = exp(x.x);
  return x.y == 0 ? cx(e, x.y) : cx(e * cos(x.y), e * sin(x.y));
}
FN T op_log(T x) { return log(x); }
FN T op_log2(T x) { return log2(x); }
FN T op_log10(T x) { return log10(x); }
FN T op_sqrt(T x) { return sqrt(x); }
FN T op_sin(T x) { return sin(x); }
FN T op_cos(T x) { return cos(x); }
FN T op_tan(T x) { return tan(x); }
FN T op_sinh(T x) { return sinh(x); }
FN T op_cosh(T x) { return cosh(x); }
FN T op_tanh(T x) { return tanh(x); }
FN T op_asin(T x) { return asin(x); }
FN T op_acos(T x) { return acos(x); }
FN T op_atan(T x) { return atan(x); }
FN T op_asinh(T x) { return asinh(x); }
FN T op_acosh(T x) { return acosh(x); }
FN T op_atanh(T x) { return atanh(x); }
FN T op_floor(T x) { return floor(x); }
FN T op_ceil(T x) { return ceil(x); }
FN T op_fix(T x) { return trunc(x); }
FN T op_round(T x) { return copysign(round(x), x); }
FN T op_sign(T x) { return isnan(x) ? x : T(x > 0) - T(x < 0); }
FN bool op_isnan(T x) { return isnan(x); }
FN bool op_isnan(Z x) { return isnan(x.x) || isnan(x.y); }
FN bool op_isinf(T x) { return isinf(x); }
FN bool op_isinf(Z x) { return isinf(x.x) || isinf(x.y); }
FN bool op_isfinite(T x) { return isfinite(x); }
FN bool op_isfinite(Z x) { return isfinite(x.x) && isfinite(x.y); }
FN Z op_floor(Z x) { return cx(op_floor(x.x), op_floor(x.y)); }
FN Z op_ceil(Z x) { return cx(op_ceil(x.x), op_ceil(x.y)); }
FN Z op_fix(Z x) { return cx(op_fix(x.x), op_fix(x.y)); }
FN Z op_round(Z x) { return cx(op_round(x.x), op_round(x.y)); }
FN bool nonzero(T x) { return x != 0; }
FN bool nonzero(Z x) { return x.x != 0 || x.y != 0; }
FN bool op_not(T x) { return x == 0; }
FN bool op_negative(T x) { return x < 0; }
FN bool op_outsideOne(T x) { return fabs(x) > 1; }
FN bool op_belowOne(T x) { return x < 1; }
FN T op_add(T x, T y) { return x + y; }
FN Z op_add(Z x, T y) { return cx(x.x + y, x.y); }
FN Z op_add(T x, Z y) { return cx(x + y.x, y.y); }
FN Z op_add(Z x, Z y) { return cx(x.x + y.x, x.y + y.y); }
FN T op_sub(T x, T y) { return x - y; }
FN Z op_sub(Z x, T y) { return cx(x.x - y, x.y); }
FN Z op_sub(T x, Z y) { return cx(x - y.x, -y.y); }
FN Z op_sub(Z x, Z y) { return cx(x.x - y.x, x.y - y.y); }
FN T op_mul(T x, T y) { return x * y; }
FN Z op_mul(Z x, T y) { return cx(x.x * y, x.y * y); }
FN Z op_mul(T x, Z y) { return cx(x * y.x, x * y.y); }
FN Z op_mul(Z x, Z y) { return cx(x.x * y.x - x.y * y.y, x.x * y.y + x.y * y.x); }
FN T op_div(T x, T y) { return x / y; }
FN Z op_div(Z x, T y) { return cx(x.x / y, x.y / y); }
FN Z op_div(Z x, Z y) {
  // Ref: Smith, Commun. ACM 5 (1962) 435. https://doi.org/10.1145/368637.368661
  if (fabs(y.x) >= fabs(y.y)) {
    T r = y.y / y.x, d = y.x + y.y * r;
    return cx((x.x + x.y * r) / d, (x.y - x.x * r) / d);
  }
  T r = y.x / y.y, d = y.x * r + y.y;
  return cx((x.x * r + x.y) / d, (x.y * r - x.x) / d);
}
FN Z op_div(T x, Z y) { return op_div(cx(x, 0), y); }
FN T op_pow(T x, T y) { return pow(x, y); }
FN T op_square(T x) { return x * x; }
FN Z op_square(Z x) { return op_mul(x, x); }
FN T op_atan2(T x, T y) { return atan2(x, y); }
FN T op_hypot(T x, T y) { return hypot(x, y); }
FN T op_max(T x, T y) { return isnan(x) ? y : isnan(y) ? x : x < y ? y : x; }
FN T op_min(T x, T y) { return isnan(x) ? y : isnan(y) ? x : y < x ? y : x; }
FN Z op_complex(T x, T y) { return cx(x, y); }
FN bool op_badpow(T x, T y) { return x < 0 && y != floor(y); }
FN bool op_eq(T x, T y) { return x == y; }
FN bool op_eq(Z x, Z y) { return x.x == y.x && x.y == y.y; }
FN bool op_eq(Z x, T y) { return x.x == y && x.y == 0; }
FN bool op_eq(T x, Z y) { return op_eq(y, x); }
template <typename U, typename V> FN bool op_ne(U x, V y) { return !op_eq(x, y); }
FN bool op_lt(T x, T y) { return x < y; }
FN bool op_le(T x, T y) { return x <= y; }
FN bool op_gt(T x, T y) { return x > y; }
FN bool op_ge(T x, T y) { return x >= y; }
FN bool op_and(T x, T y) { return x != 0 && y != 0; }
FN bool op_or(T x, T y) { return x != 0 || y != 0; }
struct Grid { ulong total; ulong n[8], a[8], b[8]; CD x, y; unsigned dims; };
struct Reduce { ulong pre, n, chunks, chunk, total; };
)CUDA";

// A null pointer stands for the one value in the parameters. I is the type of an index.
const char* const kElementwise = R"CUDA(
extern "C" __global__ void run(R* r, const A* a, const B* b, Grid p) {
  ulong g = ulong(blockIdx.x) * blockDim.x + threadIdx.x;
  if (g >= p.total) return;
  I i = 0, j = 0, q = I(g);
#ifdef FLAT
  i = q * I(p.a[0]);
  j = q * I(p.b[0]);
#else
  for (unsigned d = 0; d < p.dims; ++d) {
    I n = I(p.n[d]), t = q / n, s = d + 1 == p.dims ? q : q - t * n;
    q = t;
    i += s * I(p.a[d]);
    j += s * I(p.b[d]);
  }
#endif
  A x;
  if (a) x = a[i]; else narrow(x, p.x);
#ifdef BINARY
  B y;
  if (b) y = b[j]; else narrow(y, p.y);
  store(r[g], OP(load(x), load(y)));
#else
  store(r[g], OP(load(x)));
#endif
}
)CUDA";

// The number of values in each row of a sparse matrix that are not zero, and their copy to new places.
const char* const kCountRows = R"CUDA(
extern "C" __global__ void run(int* r, const int* starts, const A* a, ulong rows) {
  ulong g = ulong(blockIdx.x) * blockDim.x + threadIdx.x;
  if (g >= rows) return;
  int n = 0;
  for (int k = starts[g]; k < starts[g + 1]; ++k) n += nonzero(load(a[k]));
  r[g] = n;
}
)CUDA";
const char* const kPackRows = R"CUDA(
extern "C" __global__ void run(int* toColumns, A* to, const int* toStarts, const int* starts, const int* columns,
                               const A* a, ulong rows) {
  ulong g = ulong(blockIdx.x) * blockDim.x + threadIdx.x;
  if (g >= rows) return;
  int n = toStarts[g];
  for (int k = starts[g]; k < starts[g + 1]; ++k) {
    if (!nonzero(load(a[k]))) continue;
    toColumns[n] = columns[k];
    to[n++] = a[k];
  }
}
)CUDA";

const char* const kReduce = R"CUDA(
// Ref: Neumaier, Z. Angew. Math. Mech. 54 (1974) 39. https://doi.org/10.1002/zamm.19740540106
struct RealSum {
  T s, c;
  FN RealSum(T x) : s(x + T(0)), c(0) {}
  FN void add(T x) { T t = s + x; c += fabs(s) >= fabs(x) ? (s - t) + x : (x - t) + s; s = t; }
  FN T get() { return isfinite(c) ? s + c : s; }
};
template <typename V> struct Sum;
template <> struct Sum<T> : RealSum { FN Sum(T x) : RealSum(x) {} };
template <> struct Sum<Z> {
  RealSum x, y;
  FN Sum(Z z) : x(z.x), y(z.y) {}
  FN void add(Z z) { x.add(z.x); y.add(z.y); }
  FN Z get() { return cx(x.get(), y.get()); }
};
template <typename V> struct Prod { V s; FN Prod(V x) : s(x) {} FN void add(V x) { s = op_mul(s, x); } FN V get() { return s; } };
template <typename V> struct Max { V s; FN Max(V x) : s(x) {} FN void add(V x) { s = op_max(s, x); } FN V get() { return s; } };
template <typename V> struct Min { V s; FN Min(V x) : s(x) {} FN void add(V x) { s = op_min(s, x); } FN V get() { return s; } };
template <typename V> struct Any { bool s; FN Any(V x) : s(nonzero(x)) {} FN void add(V x) { s = s || nonzero(x); } FN bool get() { return s; } };
template <typename V> struct All { bool s; FN All(V x) : s(nonzero(x)) {} FN void add(V x) { s = s && nonzero(x); } FN bool get() { return s; } };
extern "C" __global__ void run(R* r, const A* a, Reduce p) {
  ulong g = ulong(blockIdx.x) * blockDim.x + threadIdx.x;
  if (g >= p.total) return;
  ulong i = g % p.pre, c = (g / p.pre) % p.chunks, k = g / p.pre / p.chunks;
  const A* x = a + i + p.pre * p.n * k;
  ulong j = c * p.chunk, end = j + p.chunk < p.n ? j + p.chunk : p.n;
  OP<decltype(load(*a))> acc(load(x[p.pre * j]));
  for (++j; j < end; ++j) acc.add(load(x[p.pre * j]));
  store(r[g], acc.get());
}
)CUDA";

struct GridParams {
  unsigned long long total, n[8], a[8], b[8];
  alignas(16) double x[2], y[2];
  unsigned dims;
};
struct ReduceParams {
  unsigned long long pre, n, chunks, chunk, total;
};

const char* typeText(Type t) {
  switch (t) {
    case Type::Logical:
      return "uchar";
    case Type::Single:
      return "float";
    case Type::Double:
      return "double";
    case Type::ComplexSingle:
      return "CF";
    default:
      return "CD";
  }
}

[[noreturn]] void fail(const std::string& what, const std::string& why) {
  raise("CUDA: " + what + ": " + why, "EigenKleid:gpuArray:deviceError");
}
[[noreturn]] void outOfMemory() { raise("Out of memory on the GPU device", "EigenKleid:gpuArray:oom"); }

#define EIGENKLEID_CUDA_DRIVER(X) \
  X(cuInit)                       \
  X(cuDeviceGetCount)             \
  X(cuDeviceGet)                  \
  X(cuDeviceGetName)              \
  X(cuDeviceTotalMem)             \
  X(cuDeviceGetAttribute)         \
  X(cuDevicePrimaryCtxRetain)     \
  X(cuCtxPushCurrent)             \
  X(cuCtxPopCurrent)              \
  X(cuStreamCreate)               \
  X(cuStreamSynchronize)          \
  X(cuMemGetInfo)                 \
  X(cuMemAlloc)                   \
  X(cuMemFree)                    \
  X(cuMemcpyHtoDAsync)            \
  X(cuMemcpyDtoHAsync)            \
  X(cuModuleLoadData)             \
  X(cuModuleGetFunction)          \
  X(cuLaunchKernel)               \
  X(cuGetErrorString)

// The functions of the driver, loaded at run time, so that programs also start on a computer without the driver.
// cuda.h defines some names as macros for a newer version of the function; the members get those names too.
struct Driver {
#define EIGENKLEID_CUDA_MEMBER(f) decltype(&::f) f = nullptr;
  EIGENKLEID_CUDA_DRIVER(EIGENKLEID_CUDA_MEMBER)
#undef EIGENKLEID_CUDA_MEMBER

  bool load() {
#ifdef _WIN32
    const HMODULE lib = LoadLibraryA("nvcuda.dll");
    auto find = [&](const char* name) { return reinterpret_cast<void*>(GetProcAddress(lib, name)); };
#else
    void* const lib = dlopen("libcuda.so.1", RTLD_NOW | RTLD_LOCAL);
    auto find = [&](const char* name) { return dlsym(lib, name); };
#endif
    if (!lib) return false;
    bool all = true;
#define EIGENKLEID_CUDA_TEXT(f) #f
#define EIGENKLEID_CUDA_LOAD(f) \
  all = (f = reinterpret_cast<decltype(f)>(find(EIGENKLEID_CUDA_TEXT(f)))) != nullptr && all;
    EIGENKLEID_CUDA_DRIVER(EIGENKLEID_CUDA_LOAD)
#undef EIGENKLEID_CUDA_LOAD
#undef EIGENKLEID_CUDA_TEXT
    return all;
  }
  void check(CUresult e, const char* what) const {
    if (e == CUDA_SUCCESS) return;
    if (e == CUDA_ERROR_OUT_OF_MEMORY) outOfMemory();
    const char* text = nullptr;
    cuGetErrorString(e, &text);
    fail(what, text ? text : "error " + std::to_string(int(e)));
  }
};

struct CudaBackend;

struct CudaBuffer : Buffer {
  CudaBackend* owner = nullptr;
  CUdeviceptr memory = 0;
  size_t capacity = 0;
  ~CudaBuffer() override;
  void read(void* to, size_t bytes) override;
};

// cuSPARSE may keep data for one shape of the product in the descriptor and in the work
// memory, so both stay together.
struct CudaSparse : Sparse {
  CudaBackend* owner = nullptr;
  int64_t n = 0;
  BufferPtr work;
  cusparseSpMatDescr_t matrix = nullptr;
  ~CudaSparse() override;
};

// All operations go to one stream, which runs them in order. So memory can be used again as soon as its buffer ends.
struct CudaBackend : Backend, Driver {
  struct Plan {
    std::vector<int64_t> key;
    cufftHandle handle;
  };

  CUdevice m_device = 0;
  CUcontext m_context = nullptr;
  CUstream m_stream = nullptr;
  cublasHandle_t m_blas = nullptr;
  cusparseHandle_t m_sparse = nullptr;
  cusolverDnHandle_t m_solver = nullptr;
  std::string m_name, m_capability;
  size_t m_total = 0, m_cached = 0;
  std::recursive_mutex m_mutex;
  std::map<std::pair<const char*, std::string>, CUfunction> m_kernels;
  std::multimap<size_t, CUdeviceptr> m_free;
  std::list<Plan> m_plans;

  // Locks the backend and makes its context the current one of the thread.
  struct Scope {
    CudaBackend& owner;
    std::lock_guard<std::recursive_mutex> lock;
    bool pushed;
    explicit Scope(CudaBackend& b)
        : owner(b), lock(b.m_mutex), pushed(b.cuCtxPushCurrent(b.m_context) == CUDA_SUCCESS) {}
    ~Scope() {
      CUcontext c;
      if (pushed) owner.cuCtxPopCurrent(&c);
    }
  };

  CudaBackend() {
    int count = 0, major = 0, minor = 0;
    if (!load() || cuInit(0) != CUDA_SUCCESS || cuDeviceGetCount(&count) != CUDA_SUCCESS || count == 0 ||
        cuDeviceGet(&m_device, 0) != CUDA_SUCCESS || cuDeviceTotalMem(&m_total, m_device) != CUDA_SUCCESS ||
        cuDevicePrimaryCtxRetain(&m_context, m_device) != CUDA_SUCCESS)
      return;
    char name[256] = "";
    cuDeviceGetName(name, sizeof name, m_device);
    m_name = name;
    cuDeviceGetAttribute(&major, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, m_device);
    cuDeviceGetAttribute(&minor, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, m_device);
    m_capability = std::to_string(major) + "." + std::to_string(minor);
    Scope scope(*this);
    if (!scope.pushed || cuStreamCreate(&m_stream, CU_STREAM_DEFAULT) != CUDA_SUCCESS) m_stream = nullptr;
  }

  bool available() const override { return m_stream != nullptr; }
  std::string api() const override { return "CUDA"; }
  std::string deviceName() const override { return m_name; }
  std::string computeCapability() const override { return m_capability; }
  bool supportsDouble() const override { return true; }
  size_t totalMemory() const override { return m_total; }
  size_t availableMemory() const override {
    CudaBackend& self = const_cast<CudaBackend&>(*this);
    Scope scope(self);
    size_t open = 0, total = 0;
    check(cuMemGetInfo(&open, &total), "the free memory is not known");
    return open + m_cached;
  }

  // ---- memory ----

  // Gives the kept memory and plans back to the device.
  void trim() {
    cuStreamSynchronize(m_stream);
    for (auto& f : m_free) cuMemFree(f.second);
    m_free.clear();
    m_cached = 0;
    for (Plan& p : m_plans) cufftDestroy(p.handle);
    m_plans.clear();
  }
  // Runs f, and once more after trim() when it returns false for a lack of memory.
  template <typename F>
  void withMemory(F&& f) {
    if (f()) return;
    trim();
    if (!f()) outOfMemory();
  }
  // Sizes in steps of 1/8 of a power of two, so that similar arrays use the same memory.
  static size_t rounded(size_t bytes) {
    size_t step = 512;
    while (step * 16 < bytes) step *= 2;
    return std::max<size_t>(1, (bytes + step - 1) / step) * step;
  }
  std::shared_ptr<CudaBuffer> allocate(size_t bytes) {
    auto r = std::make_shared<CudaBuffer>();
    if (bytes > m_total) outOfMemory();
    size_t size = rounded(bytes);
    // The smallest kept memory that is large enough, but not more than twice the size.
    auto kept = m_free.lower_bound(size);
    if (kept != m_free.end() && kept->first <= 2 * size) {
      size = kept->first;
      r->memory = kept->second;
      m_free.erase(kept);
      m_cached -= size;
    } else {
      withMemory([&] {
        const CUresult e = cuMemAlloc(&r->memory, size);
        if (e == CUDA_ERROR_OUT_OF_MEMORY) return false;
        check(e, "memory cannot be allocated");
        return true;
      });
    }
    r->capacity = size;
    r->owner = this;
    return r;
  }
  void release(CUdeviceptr memory, size_t size) {
    Scope scope(*this);
    if (m_cached + size <= m_total / 4) {
      m_free.emplace(size, memory);
      m_cached += size;
    } else {
      cuMemFree(memory);
    }
  }
  static CUdeviceptr memory(const BufferPtr& b) { return static_cast<CudaBuffer*>(b.get())->memory; }

  BufferPtr upload(const void* data, size_t bytes) override {
    Scope scope(*this);
    auto r = allocate(bytes);
    if (bytes) check(cuMemcpyHtoDAsync(r->memory, data, bytes, m_stream), "a copy to the device failed");
    check(cuStreamSynchronize(m_stream), "an operation failed");
    return r;
  }
  void download(void* to, CUdeviceptr from, size_t bytes) {
    Scope scope(*this);
    if (bytes) check(cuMemcpyDtoHAsync(to, from, bytes, m_stream), "a copy from the device failed");
    check(cuStreamSynchronize(m_stream), "an operation failed");
  }
  void wait() override {
    Scope scope(*this);
    check(cuStreamSynchronize(m_stream), "an operation failed");
  }

  // ---- kernels ----

  CUfunction kernel(const std::string& defines, const char* body) {
    CUfunction& f = m_kernels[{body, defines}];
    if (f) return f;
    const std::string source = defines + kPrelude + body;
    std::string digits = m_capability;
    digits.erase(std::remove(digits.begin(), digits.end(), '.'), digits.end());
    const std::string arch = "--gpu-architecture=compute_" + digits;
    // Products and sums stay separate operations, as on the CPU.
    const char* const options[] = {"--std=c++17", "--fmad=false", arch.c_str()};
    nvrtcProgram p = nullptr;
    nvrtcResult e = NVRTC_SUCCESS;
    // A device that is newer than the library uses the code for the default architecture.
    for (int count : {3, 2}) {
      if (p) nvrtcDestroyProgram(&p);
      e = nvrtcCreateProgram(&p, source.c_str(), "eigenkleid.cu", 0, nullptr, nullptr);
      if (e == NVRTC_SUCCESS) e = nvrtcCompileProgram(p, count, options);
      if (e != NVRTC_ERROR_INVALID_OPTION) break;
    }
    size_t n = 0;
    std::string code, log;
    if (p && e != NVRTC_SUCCESS && nvrtcGetProgramLogSize(p, &n) == NVRTC_SUCCESS && n > 1) {
      log.resize(n);
      nvrtcGetProgramLog(p, &log[0]);
    }
    if (e == NVRTC_SUCCESS) e = nvrtcGetPTXSize(p, &n);
    if (e == NVRTC_SUCCESS) {
      code.resize(n);
      e = nvrtcGetPTX(p, &code[0]);
    }
    if (p) nvrtcDestroyProgram(&p);
    if (e != NVRTC_SUCCESS) fail("a kernel does not compile", nvrtcGetErrorString(e) + ("\n" + log));
    CUmodule m;
    withMemory([&] {
      const CUresult loaded = cuModuleLoadData(&m, code.c_str());
      if (loaded == CUDA_ERROR_OUT_OF_MEMORY) return false;
      check(loaded, "a kernel cannot be loaded");
      return true;
    });
    check(cuModuleGetFunction(&f, m, "run"), "a kernel cannot be used");
    return f;
  }

  void launch(CUfunction f, int64_t total, void** args) {
    const int64_t blocks = (total + kBlock - 1) / kBlock;
    if (blocks > INT_MAX) raise("The array is too large for the GPU", "EigenKleid:gpuArray:tooLarge");
    check(cuLaunchKernel(f, unsigned(blocks), 1, 1, unsigned(kBlock), 1, 1, 0, m_stream, args, nullptr),
          "an operation cannot start");
  }

  bool has(const std::string& op, const std::vector<Type>& in) const override {
    static const std::vector<std::string> realOnly = {
        "log",  "log2",  "log10", "sqrt",     "sin",        "cos",      "tan",   "sinh", "cosh",
        "tanh", "asin",  "acos",  "atan",     "asinh",      "acosh",    "atanh", "sign", "not",
        "pow",  "atan2", "hypot", "max",      "min",        "complex",  "lt",    "le",   "gt",
        "ge",   "and",   "or",    "negative", "outsideOne", "belowOne", "badpow"};
    static const std::vector<std::string> any = {
        "id", "neg", "conj",  "real", "imag", "abs",   "angle",  "exp",   "add",   "sub",      "mul",      "div",
        "eq", "ne",  "floor", "ceil", "fix",  "round", "square", "isnan", "isinf", "isfinite", "multiply", "solve"};
    const bool cplx = std::any_of(in.begin(), in.end(), isComplex);
    return std::find(any.begin(), any.end(), op) != any.end() ||
           (!cplx && std::find(realOnly.begin(), realOnly.end(), op) != realOnly.end());
  }

  BufferPtr elementwise(const std::string& op, Type result, const std::vector<int64_t>& dims,
                        const std::vector<Operand>& in) override {
    // Neighboring dimensions join when all operands go through them in one step.
    std::vector<int64_t> n;
    std::vector<std::vector<int64_t>> st(in.size());
    int64_t total = 1;
    for (size_t d = 0; d < dims.size(); ++d) {
      total *= dims[d];
      if (dims[d] == 1) continue;
      bool join = !n.empty();
      for (size_t k = 0; join && k < in.size(); ++k) join = !in[k].buffer || in[k].stride[d] == st[k].back() * n.back();
      if (join) {
        n.back() *= dims[d];
        continue;
      }
      n.push_back(dims[d]);
      for (size_t k = 0; k < in.size(); ++k) st[k].push_back(in[k].buffer ? in[k].stride[d] : 0);
    }
    if (n.empty()) {
      n.push_back(1);
      for (auto& s : st) s.push_back(0);
    }
    if (n.size() > 8) raise("Arrays on the GPU can have 8 dimensions at most", "EigenKleid:gpuArray:tooManyDimensions");
    GridParams p = {};
    p.total = (unsigned long long)total;
    p.dims = unsigned(n.size());
    int64_t last[2] = {0, 0};
    for (size_t d = 0; d < n.size(); ++d) {
      p.n[d] = (unsigned long long)n[d];
      p.a[d] = (unsigned long long)st[0][d];
      if (in.size() > 1) p.b[d] = (unsigned long long)st[1][d];
      for (size_t k = 0; k < in.size(); ++k) last[k] += (n[d] - 1) * st[k][d];
    }
    for (size_t k = 0; k < in.size(); ++k) {
      (k ? p.y : p.x)[0] = in[k].value.real();
      (k ? p.y : p.x)[1] = in[k].value.imag();
    }
    // A logical result has the precision of the operands, any other result its own.
    bool dbl = isDouble(result);
    if (result == Type::Logical)
      dbl = std::any_of(in.begin(), in.end(), [](const Operand& x) { return isDouble(x.type); });
    const bool small = std::max({total, last[0], last[1]}) <= int64_t(UINT_MAX);
    std::string def = std::string("#define T ") + (dbl ? "double" : "float") + "\n#define OP op_" + op +
                      "\n#define I " + (small ? "unsigned" : "ulong") + "\n#define R " + typeText(result) +
                      "\n#define A " + typeText(in[0].type) + "\n#define B " + typeText(in.back().type) + "\n";
    if (n.size() == 1) def += "#define FLAT\n";
    if (in.size() > 1) def += "#define BINARY\n";
    Scope scope(*this);
    const CUfunction f = kernel(def, kElementwise);
    auto r = allocate(size_t(total) * sizeOf(result));
    CUdeviceptr a = in[0].buffer ? memory(in[0].buffer) : 0;
    CUdeviceptr b = in.size() > 1 && in[1].buffer ? memory(in[1].buffer) : 0;
    void* args[] = {&r->memory, &a, &b, &p};
    launch(f, total, args);
    return r;
  }

  BufferPtr reduce(const std::string& op, const BufferPtr& a, Type type, Type result, int64_t pre, int64_t n,
                   int64_t post) override {
    const std::string name = std::string(1, char(std::toupper(op[0]))) + op.substr(1);
    Scope scope(*this);
    BufferPtr from = a;
    do {
      const int64_t chunks = (n + kChunk - 1) / kChunk, total = pre * chunks * post;
      const CUfunction f = kernel(std::string("#define T ") +
                                      (isDouble(type) || isDouble(result) ? "double" : "float") + "\n#define OP " +
                                      name + "\n#define R " + typeText(result) + "\n#define A " + typeText(type) + "\n",
                                  kReduce);
      auto r = allocate(size_t(total) * sizeOf(result));
      ReduceParams p = {(unsigned long long)pre, (unsigned long long)n, (unsigned long long)chunks,
                        (unsigned long long)kChunk, (unsigned long long)total};
      CUdeviceptr x = memory(from);
      void* args[] = {&r->memory, &x, &p};
      launch(f, total, args);
      from = r;
      type = result;
      n = chunks;
    } while (n > 1);
    return from;
  }

  // ---- libraries ----

  BufferPtr multiply(const BufferPtr& a, const BufferPtr& b, Type type, int64_t m, int64_t k, int64_t n) override {
    if (std::max({m, k, n}) > INT_MAX) raise("The matrix is too large for the GPU", "EigenKleid:gpuArray:tooLarge");
    Scope scope(*this);
    if (!m_blas) {
      withMemory([&] {
        const cublasStatus_t e = cublasCreate(&m_blas);
        if (e == CUBLAS_STATUS_SUCCESS) return true;
        m_blas = nullptr;
        if (e != CUBLAS_STATUS_ALLOC_FAILED) fail("cuBLAS cannot start", "status " + std::to_string(int(e)));
        return false;
      });
      cublasSetStream(m_blas, m_stream);
    }
    auto r = allocate(size_t(m * n) * sizeOf(type));
    auto run = [&](auto gemm, auto one) {
      using S = decltype(one);
      const S zero = {};
      const int M = int(m), K = int(k), N = int(n);
      return gemm(m_blas, CUBLAS_OP_N, CUBLAS_OP_N, M, N, K, &one, reinterpret_cast<const S*>(memory(a)), M,
                  reinterpret_cast<const S*>(memory(b)), K, &zero, reinterpret_cast<S*>(r->memory), M);
    };
    withMemory([&] {
      const cublasStatus_t e = type == Type::Single          ? run(cublasSgemm, 1.0f)
                               : type == Type::Double        ? run(cublasDgemm, 1.0)
                               : type == Type::ComplexSingle ? run(cublasCgemm, cuComplex{1, 0})
                                                             : run(cublasZgemm, cuDoubleComplex{1, 0});
      if (e != CUBLAS_STATUS_SUCCESS && e != CUBLAS_STATUS_ALLOC_FAILED)
        fail("a matrix product failed", "cuBLAS status " + std::to_string(int(e)));
      return e == CUBLAS_STATUS_SUCCESS;
    });
    return r;
  }

  // The LU factorization of a matrix on the device, with the interface that Eigen's condition estimate needs.
  template <typename Scalar_, typename Solver_>
  struct Factors {
    using Scalar = Scalar_;
    using RealScalar = typename Eigen::NumTraits<Scalar>::Real;
    using MatrixType = Eigen::Matrix<Scalar, Eigen::Dynamic, Eigen::Dynamic>;
    using Vector = Eigen::Matrix<Scalar, Eigen::Dynamic, 1>;
    struct Adjoint {
      const Factors& factors;
      Vector solve(const Vector& b) const { return factors.solve(b, CUBLAS_OP_C); }
    };
    CudaBackend& owner;
    const Solver_& solver;
    int64_t n;
    Eigen::Index rows() const { return Eigen::Index(n); }
    Eigen::Index cols() const { return Eigen::Index(n); }
    Adjoint adjoint() const { return {*this}; }
    Vector solve(const Vector& b, cublasOperation_t op = CUBLAS_OP_N) const {
      const size_t bytes = size_t(n) * sizeof(Scalar);
      const BufferPtr x = owner.upload(b.data(), bytes);
      solver(op, 1, memory(x));
      Vector r(rows());
      x->read(r.data(), bytes);
      return r;
    }
  };

  static void checkSolver(cusolverStatus_t e, const char* what) {
    if (e != CUSOLVER_STATUS_SUCCESS) fail(what, "cuSOLVER status " + std::to_string(int(e)));
  }

  BufferPtr solve(const BufferPtr& a, const BufferPtr& b, Type type, int64_t n, int64_t m, double& rcond) override {
    if (std::max(n, m) > INT_MAX) raise("The matrix is too large for the GPU", "EigenKleid:gpuArray:tooLarge");
    Scope scope(*this);
    if (!m_solver) {
      withMemory([&] {
        const cusolverStatus_t e = cusolverDnCreate(&m_solver);
        if (e == CUSOLVER_STATUS_SUCCESS) return true;
        m_solver = nullptr;
        if (e != CUSOLVER_STATUS_ALLOC_FAILED) checkSolver(e, "cuSOLVER cannot start");
        return false;
      });
      checkSolver(cusolverDnSetStream(m_solver, m_stream), "cuSOLVER cannot start");
    }
    switch (type) {
      case Type::Single:
        return solveWith<float, float>(cusolverDnSgetrf_bufferSize, cusolverDnSgetrf, cusolverDnSgetrs, a, b, type, n,
                                       m, rcond);
      case Type::Double:
        return solveWith<double, double>(cusolverDnDgetrf_bufferSize, cusolverDnDgetrf, cusolverDnDgetrs, a, b, type, n,
                                         m, rcond);
      case Type::ComplexSingle:
        return solveWith<std::complex<float>, cuComplex>(cusolverDnCgetrf_bufferSize, cusolverDnCgetrf,
                                                         cusolverDnCgetrs, a, b, type, n, m, rcond);
      case Type::ComplexDouble:
        return solveWith<std::complex<double>, cuDoubleComplex>(cusolverDnZgetrf_bufferSize, cusolverDnZgetrf,
                                                                cusolverDnZgetrs, a, b, type, n, m, rcond);
      default:
        return nullptr;
    }
  }

  template <typename Scalar, typename S, typename Size, typename Factorize, typename Solve>
  BufferPtr solveWith(Size size, Factorize factorize, Solve solve, const BufferPtr& a, const BufferPtr& b, Type type,
                      int64_t n, int64_t m, double& rcond) {
    using RealScalar = typename Eigen::NumTraits<Scalar>::Real;
    const char* what = "a linear system cannot be solved";
    const int N = int(n);
    const RealScalar norm = norm1<RealScalar>(a, type, n);
    const BufferPtr lu = elementwise("id", type, {n * n}, {Operand{a, type, {1}, {}}});
    const BufferPtr x = elementwise("id", type, {n * m}, {Operand{b, type, {1}, {}}});
    const BufferPtr pivots = allocate(size_t(n) * sizeof(int)), info = allocate(sizeof(int));
    S* const factors = reinterpret_cast<S*>(memory(lu));
    int* const p = reinterpret_cast<int*>(memory(pivots));
    int* const state = reinterpret_cast<int*>(memory(info));
    int length = 0;
    checkSolver(size(m_solver, N, N, factors, N, &length), what);
    const BufferPtr work = allocate(size_t(length) * sizeof(S));
    // Each call can need more memory of the device.
    const auto run = [&](auto&& f) {
      withMemory([&] {
        const cusolverStatus_t e = f();
        if (e != CUSOLVER_STATUS_ALLOC_FAILED) checkSolver(e, what);
        return e == CUSOLVER_STATUS_SUCCESS;
      });
    };
    run([&] { return factorize(m_solver, N, N, factors, N, reinterpret_cast<S*>(memory(work)), p, state); });
    int zeroPivot = 0;
    info->read(&zeroPivot, sizeof zeroPivot);
    const auto solver = [&](cublasOperation_t op, int64_t columns, CUdeviceptr y) {
      run([&] { return solve(m_solver, op, N, int(columns), factors, N, p, reinterpret_cast<S*>(y), N, state); });
    };
    solver(CUBLAS_OP_N, m, memory(x));
    const Factors<Scalar, decltype(solver)> decomposition{*this, solver, n};
    rcond = zeroPivot > 0 ? 0 : double(Eigen::internal::rcond_estimate_helper(norm, decomposition));
    return x;
  }

  // The largest sum of the absolute values of a column, or NaN.
  template <typename RealScalar>
  RealScalar norm1(const BufferPtr& a, Type type, int64_t n) {
    const Type real = isDouble(type) ? Type::Double : Type::Single;
    const BufferPtr sizes = elementwise("abs", real, {n * n}, {Operand{a, type, {1}, {}}});
    Eigen::Array<RealScalar, Eigen::Dynamic, 1> sums(n);
    reduce("sum", sizes, real, real, 1, n, n)->read(sums.data(), size_t(n) * sizeof(RealScalar));
    return sums.template maxCoeff<Eigen::PropagateNaN>();
  }

  static void checkSparse(cusparseStatus_t e, const char* what) {
    if (e != CUSPARSE_STATUS_SUCCESS) fail(what, cusparseGetErrorString(e));
  }
  // True for success, false for a lack of memory.
  static bool enoughMemory(cusparseStatus_t e, const char* what) {
    if (e == CUSPARSE_STATUS_ALLOC_FAILED || e == CUSPARSE_STATUS_INSUFFICIENT_RESOURCES) return false;
    checkSparse(e, what);
    return true;
  }

  SparsePtr sparse(const Sparse& a, bool drop) override {
    Scope scope(*this);
    if (!m_sparse) {
      withMemory([&] { return enoughMemory(cusparseCreate(&m_sparse), "cuSPARSE cannot start"); });
      checkSparse(cusparseSetStream(m_sparse, m_stream), "cuSPARSE cannot start");
    }
    auto r = std::make_shared<CudaSparse>();
    static_cast<Sparse&>(*r) = a;
    r->owner = this;
    if (!drop || a.count == 0) return r;
    // Counts the values that stay in each row, and then moves them together.
    const std::string def =
        std::string("#define T ") + (isDouble(a.type) ? "double" : "float") + "\n#define A " + typeText(a.type) + "\n";
    unsigned long long rows = (unsigned long long)a.rows;
    auto kept = allocate(size_t(a.rows) * sizeof(int32_t));
    CUdeviceptr starts = memory(a.starts), columns = memory(a.columns), values = memory(a.values);
    void* counting[] = {&kept->memory, &starts, &values, &rows};
    launch(kernel(def, kCountRows), a.rows, counting);
    std::vector<int32_t> next(size_t(a.rows) + 1, 0);
    download(&next[1], kept->memory, size_t(a.rows) * sizeof(int32_t));
    for (size_t k = 1; k < next.size(); ++k) next[k] += next[k - 1];
    if (next.back() == a.count) return r;
    r->count = next.back();
    r->starts = upload(next.data(), next.size() * sizeof(int32_t));
    r->columns = allocate(size_t(r->count) * sizeof(int32_t));
    r->values = allocate(size_t(r->count) * sizeOf(a.type));
    CUdeviceptr toStarts = memory(r->starts), toColumns = memory(r->columns), toValues = memory(r->values);
    void* packing[] = {&toColumns, &toValues, &toStarts, &starts, &columns, &values, &rows};
    launch(kernel(def, kPackRows), a.rows, packing);
    return r;
  }

  // A descriptor of a matrix that ends with the scope.
  struct Descriptor {
    cusparseSpMatDescr_t matrix = nullptr;
    Descriptor(const Sparse& s, void* starts, void* columns, void* values) {
      checkSparse(cusparseCreateCsr(&matrix, s.rows, s.cols, s.count, starts, columns, values, CUSPARSE_INDEX_32I,
                                    CUSPARSE_INDEX_32I, CUSPARSE_INDEX_BASE_ZERO, dataType(s.type)),
                  "a sparse matrix cannot be used");
    }
    ~Descriptor() { cusparseDestroySpMat(matrix); }
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;
  };
  static cudaDataType dataType(Type t) {
    return t == Type::ComplexDouble   ? CUDA_C_64F
           : t == Type::ComplexSingle ? CUDA_C_32F
           : t == Type::Double        ? CUDA_R_64F
                                      : CUDA_R_32F;
  }
  static void* pointer(const BufferPtr& x) { return reinterpret_cast<void*>(memory(x)); }

  SparsePtr multiply(const SparsePtr& a, const SparsePtr& b) override {
    Scope scope(*this);
    const char* const what = "a product of sparse matrices failed";
    const cudaDataType type = dataType(a->type);
    const cuDoubleComplex one = {1, 0}, zero = {0, 0};
    const cuComplex oneSingle = {1, 0};
    const void* const alpha = isDouble(a->type) ? static_cast<const void*>(&one) : &oneSingle;
    const cusparseOperation_t plain = CUSPARSE_OPERATION_NON_TRANSPOSE;
    Sparse c;
    c.type = a->type;
    c.rows = a->rows;
    c.cols = b->cols;
    c.starts = allocate(size_t(c.rows + 1) * sizeof(int32_t));
    const Descriptor A(*a, pointer(a->starts), pointer(a->columns), pointer(a->values));
    const Descriptor B(*b, pointer(b->starts), pointer(b->columns), pointer(b->values));
    const Descriptor C(c, pointer(c.starts), nullptr, nullptr);
    struct Work {
      cusparseSpGEMMDescr_t data = nullptr;
      explicit Work(const char* what) { checkSparse(cusparseSpGEMM_createDescr(&data), what); }
      ~Work() { cusparseSpGEMM_destroyDescr(data); }
    };
    auto check = [&](cusparseStatus_t e) {
      if (!enoughMemory(e, what)) outOfMemory();
    };
    std::unique_ptr<Work> work;
    BufferPtr first, estimate;
    size_t bytes = 0;
    auto begin = [&](cusparseSpGEMMAlg_t alg) {
      work = std::make_unique<Work>(what);
      check(cusparseSpGEMM_workEstimation(m_sparse, plain, plain, alpha, A.matrix, B.matrix, &zero, C.matrix, type, alg,
                                          work->data, &bytes, nullptr));
      first = allocate(bytes);
      check(cusparseSpGEMM_workEstimation(m_sparse, plain, plain, alpha, A.matrix, B.matrix, &zero, C.matrix, type, alg,
                                          work->data, &bytes, pointer(first)));
    };
    cusparseSpGEMMAlg_t alg = CUSPARSE_SPGEMM_DEFAULT;
    begin(alg);
#if CUSPARSE_VERSION >= 12000
    // The work memory grows with the number of products of values, so many products are computed in parts. All steps
    // need the same algorithm.
    int64_t products = 0;
    checkSparse(cusparseSpGEMM_getNumProducts(work->data, &products), what);
    if (products > kProducts) {
      alg = CUSPARSE_SPGEMM_ALG3;
      begin(alg);
      const float part = float(double(kProducts) / double(products));
      size_t size = 0;
      check(cusparseSpGEMM_estimateMemory(m_sparse, plain, plain, alpha, A.matrix, B.matrix, &zero, C.matrix, type, alg,
                                          work->data, part, &size, nullptr, nullptr));
      estimate = allocate(size);
      check(cusparseSpGEMM_estimateMemory(m_sparse, plain, plain, alpha, A.matrix, B.matrix, &zero, C.matrix, type, alg,
                                          work->data, part, &size, pointer(estimate), &bytes));
    }
#endif
    if (alg == CUSPARSE_SPGEMM_DEFAULT)
      check(cusparseSpGEMM_compute(m_sparse, plain, plain, alpha, A.matrix, B.matrix, &zero, C.matrix, type, alg,
                                   work->data, &bytes, nullptr));
    const BufferPtr second = allocate(bytes);
    check(cusparseSpGEMM_compute(m_sparse, plain, plain, alpha, A.matrix, B.matrix, &zero, C.matrix, type, alg,
                                 work->data, &bytes, pointer(second)));
    int64_t rows = 0, cols = 0;
    checkSparse(cusparseSpMatGetSize(C.matrix, &rows, &cols, &c.count), what);
    if (c.count >= INT_MAX) raise("The matrix is too large for the GPU", "EigenKleid:gpuArray:tooLarge");
    c.columns = allocate(size_t(c.count) * sizeof(int32_t));
    c.values = allocate(size_t(c.count) * sizeOf(c.type));
    checkSparse(cusparseCsrSetPointers(C.matrix, pointer(c.starts), pointer(c.columns), pointer(c.values)), what);
    if (c.count)
      check(cusparseSpGEMM_copy(m_sparse, plain, plain, alpha, A.matrix, B.matrix, &zero, C.matrix, type, alg,
                                work->data));
    return sparse(c, true);
  }

  BufferPtr multiply(const SparsePtr& a, const BufferPtr& b, int64_t n) override {
    CudaSparse& s = *static_cast<CudaSparse*>(a.get());
    Scope scope(*this);
    const cudaDataType type = dataType(s.type);
    // The factors in the largest type; the real types read the first part.
    const cuDoubleComplex one = {1, 0}, zero = {0, 0};
    const cuComplex oneSingle = {1, 0};
    const void* const alpha = isDouble(s.type) ? static_cast<const void*>(&one) : &oneSingle;
    const char* const what = "a sparse matrix product failed";
    const BufferPtr r = allocate(size_t(s.rows * n) * sizeOf(s.type));
    struct Dense {
      cusparseDnMatDescr_t matrix = nullptr;
      ~Dense() {
        if (matrix) cusparseDestroyDnMat(matrix);
      }
    } x, y;
    checkSparse(cusparseCreateDnMat(&x.matrix, s.cols, n, s.cols, pointer(b), type, CUSPARSE_ORDER_COL), what);
    checkSparse(cusparseCreateDnMat(&y.matrix, s.rows, n, s.rows, pointer(r), type, CUSPARSE_ORDER_COL), what);
    const cusparseOperation_t plain = CUSPARSE_OPERATION_NON_TRANSPOSE;
    if (s.n != n) {
      s.n = 0;
      if (s.matrix) cusparseDestroySpMat(s.matrix);
      s.matrix = nullptr;
      checkSparse(
          cusparseCreateCsr(&s.matrix, s.rows, s.cols, s.count, pointer(s.starts), pointer(s.columns),
                            pointer(s.values), CUSPARSE_INDEX_32I, CUSPARSE_INDEX_32I, CUSPARSE_INDEX_BASE_ZERO, type),
          what);
      size_t bytes = 0;
      checkSparse(cusparseSpMM_bufferSize(m_sparse, plain, plain, alpha, s.matrix, x.matrix, &zero, y.matrix, type,
                                          CUSPARSE_SPMM_ALG_DEFAULT, &bytes),
                  what);
      s.work = allocate(bytes);
      s.n = n;
    }
    withMemory([&] {
      return enoughMemory(cusparseSpMM(m_sparse, plain, plain, alpha, s.matrix, x.matrix, &zero, y.matrix, type,
                                       CUSPARSE_SPMM_ALG_DEFAULT, pointer(s.work)),
                          what);
    });
    return r;
  }

  SparsePtr transpose(const SparsePtr& a, bool conjugate) override {
    Scope scope(*this);
    const char* const what = "a sparse matrix cannot be transposed";
    BufferPtr values = a->values;
    if (conjugate && isComplex(a->type)) {
      Operand x;
      x.buffer = values;
      x.type = a->type;
      x.stride = {1};
      values = elementwise("conj", a->type, {a->count}, {x});
    }
    Sparse c;
    c.type = a->type;
    c.rows = a->cols;
    c.cols = a->rows;
    c.count = a->count;
    c.starts = allocate(size_t(c.rows + 1) * sizeof(int32_t));
    c.columns = allocate(size_t(c.count) * sizeof(int32_t));
    c.values = allocate(size_t(c.count) * sizeOf(c.type));
    size_t bytes = 0;
    BufferPtr work;
    auto run = [&](auto f, auto last) {
      return f(m_sparse, int(a->rows), int(a->cols), int(a->count), pointer(values), index(a->starts),
               index(a->columns), pointer(c.values), index(c.starts), index(c.columns), dataType(a->type),
               CUSPARSE_ACTION_NUMERIC, CUSPARSE_INDEX_BASE_ZERO, CUSPARSE_CSR2CSC_ALG1, last);
    };
    checkSparse(run(cusparseCsr2cscEx2_bufferSize, &bytes), what);
    work = allocate(bytes);
    withMemory([&] { return enoughMemory(run(cusparseCsr2cscEx2, pointer(work)), what); });
    return sparse(c, false);
  }
  static int* index(const BufferPtr& x) { return reinterpret_cast<int*>(memory(x)); }

  SparsePtr add(const SparsePtr& a, const SparsePtr& b, bool subtract) override {
    if (!isDouble(a->type)) return nullptr;
    Scope scope(*this);
    const char* const what = "a sum of sparse matrices failed";
    struct Info {
      cusparseMatDescr_t matrix = nullptr;
      explicit Info(const char* w) { checkSparse(cusparseCreateMatDescr(&matrix), w); }
      ~Info() { cusparseDestroyMatDescr(matrix); }
    } info(what);
    Sparse c;
    c.type = a->type;
    c.rows = a->rows;
    c.cols = a->cols;
    c.starts = allocate(size_t(c.rows + 1) * sizeof(int32_t));
    const int m = int(a->rows), n = int(a->cols), p = int(a->count), q = int(b->count);
    if (a->count + b->count > INT_MAX) raise("The matrix is too large for the GPU", "EigenKleid:gpuArray:tooLarge");
    auto run = [&](auto sizes, auto sum, auto one) {
      using S = decltype(one);
      const S first = one, second = signedOne(one, subtract);
      const S *av = reinterpret_cast<const S*>(memory(a->values)), *bv = reinterpret_cast<const S*>(memory(b->values));
      size_t bytes = 0;
      checkSparse(
          sizes(m_sparse, m, n, &first, info.matrix, p, av, index(a->starts), index(a->columns), &second, info.matrix,
                q, bv, index(b->starts), index(b->columns), info.matrix, nullptr, index(c.starts), nullptr, &bytes),
          what);
      const BufferPtr work = allocate(bytes);
      int count = 0;
      checkSparse(cusparseXcsrgeam2Nnz(m_sparse, m, n, info.matrix, p, index(a->starts), index(a->columns), info.matrix,
                                       q, index(b->starts), index(b->columns), info.matrix, index(c.starts), &count,
                                       pointer(work)),
                  what);
      c.count = count;
      c.columns = allocate(size_t(count) * sizeof(int32_t));
      c.values = allocate(size_t(count) * sizeOf(c.type));
      checkSparse(sum(m_sparse, m, n, &first, info.matrix, p, av, index(a->starts), index(a->columns), &second,
                      info.matrix, q, bv, index(b->starts), index(b->columns), info.matrix,
                      reinterpret_cast<S*>(memory(c.values)), index(c.starts), index(c.columns), pointer(work)),
                  what);
    };
    if (isComplex(a->type))
      run(cusparseZcsrgeam2_bufferSizeExt, cusparseZcsrgeam2, cuDoubleComplex{1, 0});
    else
      run(cusparseDcsrgeam2_bufferSizeExt, cusparseDcsrgeam2, 1.0);
    return sparse(c, true);
  }
  static double signedOne(double, bool negative) { return negative ? -1 : 1; }
  static cuDoubleComplex signedOne(cuDoubleComplex, bool negative) { return {negative ? -1.0 : 1.0, 0}; }

  BufferPtr full(const SparsePtr& a) override {
    Scope scope(*this);
    const char* const what = "a sparse matrix cannot be made full";
    const BufferPtr r = allocate(size_t(a->rows) * size_t(a->cols) * sizeOf(a->type));
    const Descriptor A(*a, pointer(a->starts), pointer(a->columns), pointer(a->values));
    struct Dense {
      cusparseDnMatDescr_t matrix = nullptr;
      ~Dense() {
        if (matrix) cusparseDestroyDnMat(matrix);
      }
    } y;
    checkSparse(
        cusparseCreateDnMat(&y.matrix, a->rows, a->cols, a->rows, pointer(r), dataType(a->type), CUSPARSE_ORDER_COL),
        what);
    size_t bytes = 0;
    checkSparse(
        cusparseSparseToDense_bufferSize(m_sparse, A.matrix, y.matrix, CUSPARSE_SPARSETODENSE_ALG_DEFAULT, &bytes),
        what);
    const BufferPtr work = allocate(bytes);
    withMemory([&] {
      return enoughMemory(
          cusparseSparseToDense(m_sparse, A.matrix, y.matrix, CUSPARSE_SPARSETODENSE_ALG_DEFAULT, pointer(work)), what);
    });
    return r;
  }

  // The plan for batch transforms of length n; false when there is no memory, and a zero handle for a bad size.
  bool plan(Type type, int64_t n, int64_t stride, int64_t dist, int64_t batch, cufftHandle& h) {
    const std::vector<int64_t> key = {int64_t(type), n, stride, dist, batch};
    for (auto p = m_plans.begin(); p != m_plans.end(); ++p) {
      if (p->key != key) continue;
      m_plans.splice(m_plans.begin(), m_plans, p);
      h = p->handle;
      return true;
    }
    if (m_plans.size() == kPlans) {
      cufftDestroy(m_plans.back().handle);
      m_plans.pop_back();
    }
    long long length = n;
    size_t work = 0;
    cufftResult e = cufftCreate(&h);
    if (e == CUFFT_SUCCESS) {
      e = cufftMakePlanMany64(h, 1, &length, &length, stride, dist, &length, stride, dist,
                              type == Type::ComplexDouble ? CUFFT_Z2Z : CUFFT_C2C, batch, &work);
      if (e == CUFFT_SUCCESS) e = cufftSetStream(h, m_stream);
      if (e != CUFFT_SUCCESS) cufftDestroy(h);
    }
    if (e == CUFFT_ALLOC_FAILED) return false;
    if (e == CUFFT_INVALID_SIZE) return h = 0, true;
    if (e != CUFFT_SUCCESS) fail("a transform cannot be planned", "cuFFT result " + std::to_string(int(e)));
    m_plans.push_front({key, h});
    return true;
  }

  BufferPtr fft(const BufferPtr& a, Type type, int64_t pre, int64_t n, int64_t post, bool inverse) override {
    const std::vector<int64_t> dims = {pre * n * post};
    Operand x, scale;
    x.buffer = a;
    x.type = type;
    x.stride = {1};
    if (n == 1) return elementwise("id", type, dims, {x});
    Scope scope(*this);
    // One plan does all lines of a page, or the lines with one offset in all pages.
    const bool pages = post <= pre;
    const int64_t repeats = pages ? post : pre;
    auto r = allocate(size_t(dims[0]) * sizeOf(type));
    cufftHandle h = 0;
    withMemory([&] { return plan(type, n, pre, pages ? 1 : pre * n, pages ? pre : post, h); });
    if (!h) return nullptr;
    const int direction = inverse ? CUFFT_INVERSE : CUFFT_FORWARD;
    for (int64_t i = 0; i < repeats; ++i) {
      const size_t offset = size_t(pages ? i * pre * n : i) * sizeOf(type);
      const CUdeviceptr from = memory(a) + offset, to = r->memory + offset;
      const cufftResult e =
          type == Type::ComplexDouble
              ? cufftExecZ2Z(h, reinterpret_cast<cufftDoubleComplex*>(from), reinterpret_cast<cufftDoubleComplex*>(to),
                             direction)
              : cufftExecC2C(h, reinterpret_cast<cufftComplex*>(from), reinterpret_cast<cufftComplex*>(to), direction);
      if (e != CUFFT_SUCCESS) fail("a transform failed", "cuFFT result " + std::to_string(int(e)));
    }
    if (!inverse) return r;
    x.buffer = r;
    scale.type = isDouble(type) ? Type::Double : Type::Single;
    scale.value = double(n);
    return elementwise("div", type, dims, {x, scale});
  }
};

CudaBuffer::~CudaBuffer() {
  if (owner) owner->release(memory, capacity);
}
CudaSparse::~CudaSparse() {
  if (!matrix) return;
  CudaBackend::Scope scope(*owner);
  cusparseDestroySpMat(matrix);
}
void CudaBuffer::read(void* to, size_t bytes) { owner->download(to, memory, bytes); }

}  // namespace

Backend* cudaBackend() {
  static CudaBackend* const b = new CudaBackend;
  return b;
}

}  // namespace gpu
}  // namespace EigenKleid
