// Eigenkleid: the Metal backend for single precision arrays on Apple GPUs.
// SPDX-License-Identifier: MPL-2.0
#include "Eigenkleid/Gpu.h"
#include "Eigenkleid/Ops.h"

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalPerformanceShaders/MetalPerformanceShaders.h>
#import <MetalPerformanceShadersGraph/MetalPerformanceShadersGraph.h>

#include <atomic>
#include <cstring>
#include <map>
#include <mutex>

namespace Eigenkleid {
namespace gpu {
namespace {

using internal::raise;

constexpr int64_t kChunk = 256;  // values that one thread reduces

// Operators for real (float) and complex (float2) values.
const char* const kPrelude = R"MSL(
#include <metal_stdlib>
using namespace metal;
typedef float2 C;
inline float load(uchar x) { return float(x); }
inline float load(float x) { return x; }
inline C load(C x) { return x; }
inline C cx(float x) { return C(x, 0); }
inline C cx(C x) { return x; }
inline float op_id(float x) { return x; }
inline C op_id(C x) { return x; }
inline float op_neg(float x) { return -x; }
inline C op_neg(C x) { return -x; }
inline float op_conj(float x) { return x; }
inline C op_conj(C x) { return C(x.x, -x.y); }
inline float op_real(float x) { return x; }
inline float op_real(C x) { return x.x; }
inline float op_imag(float x) { return 0; }
inline float op_imag(C x) { return x.y; }
inline float hyp(float x, float y) {
  if (isinf(x) || isinf(y)) return INFINITY;
  if (isnan(x) || isnan(y)) return NAN;
  float a = max(abs(x), abs(y)), b = min(abs(x), abs(y));
  if (a == 0) return 0;
  float q = b / a;
  return a * sqrt(1 + q * q);
}
inline float op_abs(float x) { return abs(x); }
inline float op_abs(C x) { return hyp(x.x, x.y); }
inline float op_angle(float x) { return isnan(x) ? x : signbit(x) ? M_PI_F : 0.0f; }
inline float op_angle(C x) { return precise::atan2(x.y, x.x); }
inline float op_exp(float x) { return precise::exp(x); }
inline C op_exp(C x) {
  float e = precise::exp(x.x);
  return x.y == 0 ? C(e, x.y) : C(e * precise::cos(x.y), e * precise::sin(x.y));
}
inline float op_log(float x) { return precise::log(x); }
inline float op_log2(float x) { return precise::log2(x); }
inline float op_log10(float x) { return precise::log10(x); }
inline float op_sqrt(float x) { return precise::sqrt(x); }
inline float op_sin(float x) { return precise::sin(x); }
inline float op_cos(float x) { return precise::cos(x); }
inline float op_tan(float x) { return precise::tan(x); }
inline float op_sinh(float x) { return precise::sinh(x); }
inline float op_cosh(float x) { return precise::cosh(x); }
inline float op_tanh(float x) { return precise::tanh(x); }
inline float op_asin(float x) { return precise::asin(x); }
inline float op_acos(float x) { return precise::acos(x); }
inline float op_atan(float x) { return x == 0 ? x : precise::atan(x); }
inline float op_asinh(float x) { return precise::asinh(x); }
inline float op_acosh(float x) { return precise::acosh(x); }
inline float op_atanh(float x) { return precise::atanh(x); }
inline float op_floor(float x) { return floor(x); }
inline float op_ceil(float x) { return ceil(x); }
inline float op_fix(float x) { return trunc(x); }
inline float op_round(float x) { return copysign(round(x), x); }
inline float op_sign(float x) { return isnan(x) ? x : float(x > 0) - float(x < 0); }
inline bool op_isnan(float x) { return isnan(x); }
inline bool op_isnan(C x) { return isnan(x.x) || isnan(x.y); }
inline bool op_isinf(float x) { return isinf(x); }
inline bool op_isinf(C x) { return isinf(x.x) || isinf(x.y); }
inline bool op_isfinite(float x) { return isfinite(x); }
inline bool op_isfinite(C x) { return isfinite(x.x) && isfinite(x.y); }
inline bool op_not(float x) { return x == 0; }
inline bool op_negative(float x) { return x < 0; }
inline bool op_outsideOne(float x) { return abs(x) > 1; }
inline bool op_belowOne(float x) { return x < 1; }
inline float op_add(float x, float y) { return x + y; }
inline C op_add(C x, float y) { return C(x.x + y, x.y); }
inline C op_add(float x, C y) { return C(x + y.x, y.y); }
inline C op_add(C x, C y) { return x + y; }
inline float op_sub(float x, float y) { return x - y; }
inline C op_sub(C x, float y) { return C(x.x - y, x.y); }
inline C op_sub(float x, C y) { return C(x - y.x, -y.y); }
inline C op_sub(C x, C y) { return x - y; }
inline float op_mul(float x, float y) { return x * y; }
inline C op_mul(C x, float y) { return x * y; }
inline C op_mul(float x, C y) { return x * y; }
inline C op_mul(C x, C y) { return C(x.x * y.x - x.y * y.y, x.x * y.y + x.y * y.x); }
inline float op_div(float x, float y) { return x / y; }
inline C op_div(C x, float y) { return x / y; }
inline C op_div(C x, C y) {
  // R. L. Smith, Algorithm 116: Complex division, Commun. ACM 5 (1962).
  if (abs(y.x) >= abs(y.y)) {
    float r = y.y / y.x, d = y.x + y.y * r;
    return C((x.x + x.y * r) / d, (x.y - x.x * r) / d);
  }
  float r = y.x / y.y, d = y.x * r + y.y;
  return C((x.x * r + x.y) / d, (x.y * r - x.x) / d);
}
inline C op_div(float x, C y) { return op_div(C(x, 0), y); }
inline float op_pow(float x, float y) { return precise::pow(x, y); }
inline float op_square(float x) { return x * x; }
inline C op_square(C x) { return op_mul(x, x); }
inline float op_atan2(float x, float y) { return precise::atan2(x, y); }
inline float op_hypot(float x, float y) { return hyp(x, y); }
inline float op_max(float x, float y) { return isnan(x) ? y : isnan(y) ? x : x < y ? y : x; }
inline float op_min(float x, float y) { return isnan(x) ? y : isnan(y) ? x : y < x ? y : x; }
inline C op_complex(float x, float y) { return C(x, y); }
inline bool op_badpow(float x, float y) { return x < 0 && y != floor(y); }
template <typename A, typename B> inline bool op_eq(A x, B y) { return all(cx(x) == cx(y)); }
inline bool op_eq(float x, float y) { return x == y; }
template <typename A, typename B> inline bool op_ne(A x, B y) { return !op_eq(x, y); }
inline bool op_lt(float x, float y) { return x < y; }
inline bool op_le(float x, float y) { return x <= y; }
inline bool op_gt(float x, float y) { return x > y; }
inline bool op_ge(float x, float y) { return x >= y; }
inline bool op_and(float x, float y) { return x != 0 && y != 0; }
inline bool op_or(float x, float y) { return x != 0 || y != 0; }
struct Grid { uint n[8]; uint a[8]; uint b[8]; };
struct Reduce { uint pre, n, chunks, chunk; };
)MSL";

const char* const kElementwise = R"MSL(
kernel void run(device R* r [[buffer(0)]], constant Grid& p [[buffer(1)]], device const A* a [[buffer(2)]],
#ifdef BINARY
                device const B* b [[buffer(3)]],
#endif
                uint g [[thread_position_in_grid]]) {
  uint i = 0, j = 0, q = g;
  for (uint d = 0; d < ND; ++d) {
    uint s = d + 1 == ND ? q : q % p.n[d];
    q /= p.n[d];
    i += s * p.a[d];
    j += s * p.b[d];
  }
#ifdef BINARY
  r[g] = R(OP(load(a[i]), load(b[j])));
#else
  r[g] = R(OP(load(a[i])));
#endif
}
)MSL";

const char* const kReduce = R"MSL(
template <typename T> struct Sum {
  T s, c;
  Sum(T x) : s(x + T(0)), c(0) {}
  // A. Neumaier, Z. Angew. Math. Mech. 54 (1974): the sum with a correction.
  void add(T x) { T t = s + x; c += select((x - t) + s, (s - t) + x, abs(s) >= abs(x)); s = t; }
  T get() { return select(s, s + c, isfinite(c)); }
};
template <typename T> struct Prod { T s; Prod(T x) : s(x) {} void add(T x) { s = op_mul(s, x); } T get() { return s; } };
template <typename T> struct Max { T s; Max(T x) : s(x) {} void add(T x) { s = op_max(s, x); } T get() { return s; } };
template <typename T> struct Min { T s; Min(T x) : s(x) {} void add(T x) { s = op_min(s, x); } T get() { return s; } };
template <typename T> struct Any { bool s; Any(T x) : s(any(x != 0)) {} void add(T x) { s = s || any(x != 0); } bool get() { return s; } };
template <typename T> struct All { bool s; All(T x) : s(any(x != 0)) {} void add(T x) { s = s && any(x != 0); } bool get() { return s; } };
kernel void run(device R* r [[buffer(0)]], constant Reduce& p [[buffer(1)]], device const A* a [[buffer(2)]],
                uint g [[thread_position_in_grid]]) {
  uint i = g % p.pre, c = (g / p.pre) % p.chunks, k = g / p.pre / p.chunks;
  device const A* x = a + i + ulong(p.pre) * p.n * k;
  uint j = c * p.chunk, end = min(p.n, j + p.chunk);
  OP<decltype(load(a[0]))> acc(load(x[ulong(p.pre) * j]));
  for (++j; j < end; ++j) acc.add(load(x[ulong(p.pre) * j]));
  r[g] = R(acc.get());
}
)MSL";

const char* typeText(Type t)
{
  return t == Type::Logical ? "uchar" : t == Type::Single ? "float" : "C";
}

[[noreturn]] void fail(NSError* e, const char* what)
{
  raise(std::string("Metal: ") + what +
            (e ? ": " + std::string(e.localizedDescription.UTF8String) : ""),
        "Eigenkleid:gpuArray:deviceError");
}

struct MetalBuffer : Buffer {
  id<MTLBuffer> memory;
  id<MTLCommandBuffer> writer;
  void read(void* to, size_t bytes) override
  {
    if (writer) {
      [writer waitUntilCompleted];
      if (writer.status == MTLCommandBufferStatusError)
        fail(writer.error, "an operation failed");
    }
    std::memcpy(to, memory.contents, bytes);
  }
};

struct GridParams {
  uint32_t n[8], a[8], b[8];
};
struct ReduceParams {
  uint32_t pre, n, chunks, chunk;
};

struct MetalBackend : Backend {
  id<MTLDevice> m_device;
  id<MTLCommandQueue> m_queue;
  std::mutex m_mutex;
  std::map<std::string, id<MTLComputePipelineState>> m_pipelines;
  id<MTLCommandBuffer> m_last;

  MetalBackend()
  {
    @autoreleasepool {
      id<MTLDevice> d = MTLCreateSystemDefaultDevice();
      if (!d || !d.hasUnifiedMemory || ![d supportsFamily:MTLGPUFamilyApple7])
        return;
      m_device = d;
      m_queue = [d newCommandQueue];
    }
  }
  bool available() const override { return m_queue != nil; }
  std::string api() const override { return "Metal"; }
  std::string deviceName() const override { return m_device.name.UTF8String; }
  size_t totalMemory() const override
  {
    return size_t(m_device.recommendedMaxWorkingSetSize);
  }
  size_t availableMemory() const override
  {
    const size_t used = size_t(m_device.currentAllocatedSize),
                 all = totalMemory();
    return used < all ? all - used : 0;
  }

  std::shared_ptr<MetalBuffer> allocate(size_t bytes)
  {
    auto r = std::make_shared<MetalBuffer>();
    if (bytes <= m_device.maxBufferLength)
      r->memory = [m_device newBufferWithLength:std::max<size_t>(bytes, 4)
                                        options:MTLResourceStorageModeShared];
    if (!r->memory)
      raise("Out of memory on the GPU device", "Eigenkleid:gpuArray:oom");
    return r;
  }
  BufferPtr upload(const void* data, size_t bytes) override
  {
    @autoreleasepool {
      auto r = allocate(bytes);
      std::memcpy(r->memory.contents, data, bytes);
      return r;
    }
  }
  static id<MTLBuffer> memory(const BufferPtr& b)
  {
    return static_cast<MetalBuffer*>(b.get())->memory;
  }

  void submit(id<MTLCommandBuffer> cb, MetalBuffer& result)
  {
    result.writer = cb;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_last = cb;
  }
  void wait() override
  {
    id<MTLCommandBuffer> cb;
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      cb = m_last;
    }
    [cb waitUntilCompleted];
  }

  id<MTLComputePipelineState> pipeline(const std::string& defines,
                                       const char* body)
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto& p = m_pipelines[defines + (body == kReduce ? "r" : "e")];
    if (p) return p;
    MTLCompileOptions* opt = [MTLCompileOptions new];
    if (@available(macOS 15.0, *)) {
      opt.mathMode = MTLMathModeSafe;
    }
    else {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
      opt.fastMathEnabled = NO;
#pragma clang diagnostic pop
    }
    NSError* e = nil;
    const std::string source = kPrelude + defines + body;
    id<MTLLibrary> lib = [m_device newLibraryWithSource:@(source.c_str())
                                                options:opt
                                                  error:&e];
    if (!lib) fail(e, "a kernel does not compile");
    p = [m_device
        newComputePipelineStateWithFunction:[lib newFunctionWithName:@"run"]
                                      error:&e];
    if (!p) fail(e, "a kernel cannot be used");
    return p;
  }

  static void dispatch(id<MTLComputeCommandEncoder> enc,
                       id<MTLComputePipelineState> p, int64_t total)
  {
    [enc dispatchThreads:MTLSizeMake(NSUInteger(total), 1, 1)
        threadsPerThreadgroup:MTLSizeMake(p.maxTotalThreadsPerThreadgroup, 1,
                                          1)];
  }

  bool has(const std::string& op, const std::vector<Type>& in) const override
  {
    static const std::vector<std::string> realOnly = {
        "log",        "log2",     "log10", "sqrt",  "sin",  "cos",   "tan",
        "sinh",       "cosh",     "tanh",  "asin",  "acos", "atan",  "asinh",
        "acosh",      "atanh",    "floor", "ceil",  "fix",  "round", "sign",
        "not",        "pow",      "atan2", "hypot", "max",  "min",   "complex",
        "lt",         "le",       "gt",    "ge",    "and",  "or",    "negative",
        "outsideOne", "belowOne", "badpow"};
    static const std::vector<std::string> any = {
        "id",    "neg", "conj",   "real",  "imag",  "abs",
        "angle", "exp", "add",    "sub",   "mul",   "div",
        "eq",    "ne",  "square", "isnan", "isinf", "isfinite"};
    const bool cplx =
        std::find(in.begin(), in.end(), Type::ComplexSingle) != in.end();
    return std::find(any.begin(), any.end(), op) != any.end() ||
           (!cplx &&
            std::find(realOnly.begin(), realOnly.end(), op) != realOnly.end());
  }

  BufferPtr elementwise(const std::string& op, Type result,
                        const std::vector<int64_t>& dims,
                        const std::vector<Operand>& in) override
  {
    @autoreleasepool {
      // Neighboring dimensions join when all operands go through them in one
      // step.
      std::vector<int64_t> n;
      std::vector<std::vector<int64_t>> st(in.size());
      int64_t total = 1;
      for (size_t d = 0; d < dims.size(); ++d) {
        total *= dims[d];
        if (dims[d] == 1) continue;
        bool join = !n.empty();
        for (size_t k = 0; join && k < in.size(); ++k)
          join = !in[k].buffer || in[k].stride[d] == st[k].back() * n.back();
        if (join) {
          n.back() *= dims[d];
          continue;
        }
        n.push_back(dims[d]);
        for (size_t k = 0; k < in.size(); ++k)
          st[k].push_back(in[k].buffer ? in[k].stride[d] : 0);
      }
      if (n.empty()) {
        n.push_back(1);
        for (auto& s : st) s.push_back(0);
      }
      if (n.size() > 8)
        raise("Arrays on the GPU can have 8 dimensions at most",
              "Eigenkleid:gpuArray:tooManyDimensions");
      GridParams p = {};
      for (size_t d = 0; d < n.size(); ++d) {
        p.n[d] = uint32_t(n[d]);
        p.a[d] = uint32_t(st[0][d]);
        if (in.size() > 1) p.b[d] = uint32_t(st[1][d]);
      }
      std::string def = "#define OP op_" + op + "\n#define ND " +
                        std::to_string(n.size()) + "\n#define R " +
                        typeText(result) + "\n#define A " +
                        typeText(in[0].type) + "\n";
      if (in.size() > 1)
        def += std::string("#define BINARY\n#define B ") +
               typeText(in[1].type) + "\n";
      id<MTLComputePipelineState> pipe = pipeline(def, kElementwise);
      auto r = allocate(size_t(total) * sizeOf(result));
      id<MTLCommandBuffer> cb = [m_queue commandBuffer];
      id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
      [enc setComputePipelineState:pipe];
      [enc setBuffer:r->memory offset:0 atIndex:0];
      [enc setBytes:&p length:sizeof p atIndex:1];
      for (size_t k = 0; k < in.size(); ++k) {
        if (in[k].buffer)
          [enc setBuffer:memory(in[k].buffer) offset:0 atIndex:2 + k];
        else {
          const std::complex<float> value(in[k].value);
          [enc setBytes:&value length:sizeof value atIndex:2 + k];
        }
      }
      dispatch(enc, pipe, total);
      [enc endEncoding];
      [cb commit];
      submit(cb, *r);
      return r;
    }
  }

  BufferPtr reduce(const std::string& op, const BufferPtr& a, Type type,
                   Type result, int64_t pre, int64_t n, int64_t post) override
  {
    @autoreleasepool {
      const std::string name =
          std::string(1, char(std::toupper(op[0]))) + op.substr(1);
      id<MTLCommandBuffer> cb = [m_queue commandBuffer];
      id<MTLBuffer> from = memory(a);
      std::shared_ptr<MetalBuffer> r;
      do {
        const int64_t chunks = (n + kChunk - 1) / kChunk;
        id<MTLComputePipelineState> pipe =
            pipeline("#define OP " + name + "\n#define R " + typeText(result) +
                         "\n#define A " + typeText(type) + "\n",
                     kReduce);
        r = allocate(size_t(pre * chunks * post) * sizeOf(result));
        const ReduceParams p = {uint32_t(pre), uint32_t(n), uint32_t(chunks),
                                uint32_t(kChunk)};
        id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
        [enc setComputePipelineState:pipe];
        [enc setBuffer:r->memory offset:0 atIndex:0];
        [enc setBytes:&p length:sizeof p atIndex:1];
        [enc setBuffer:from offset:0 atIndex:2];
        dispatch(enc, pipe, pre * chunks * post);
        [enc endEncoding];
        from = r->memory;
        type = result;
        n = chunks;
      } while (n > 1);
      [cb commit];
      submit(cb, *r);
      return r;
    }
  }

  // MPS matrices are row-major, so the product is computed as C' = B' * A'.
  BufferPtr multiply(const BufferPtr& a, const BufferPtr& b, Type, int64_t m,
                     int64_t k, int64_t n) override
  {
    @autoreleasepool {
      auto matrix = [](id<MTLBuffer> x, int64_t rows, int64_t cols) {
        MPSMatrixDescriptor* d =
            [MPSMatrixDescriptor matrixDescriptorWithRows:NSUInteger(rows)
                                                  columns:NSUInteger(cols)
                                                 rowBytes:NSUInteger(cols) * 4
                                                 dataType:MPSDataTypeFloat32];
        return [[MPSMatrix alloc] initWithBuffer:x descriptor:d];
      };
      auto r = allocate(size_t(m * n) * 4);
      MPSMatrixMultiplication* mul =
          [[MPSMatrixMultiplication alloc] initWithDevice:m_device
                                               resultRows:NSUInteger(n)
                                            resultColumns:NSUInteger(m)
                                          interiorColumns:NSUInteger(k)];
      id<MTLCommandBuffer> cb = [m_queue commandBuffer];
      [mul encodeToCommandBuffer:cb
                      leftMatrix:matrix(memory(b), n, k)
                     rightMatrix:matrix(memory(a), k, m)
                    resultMatrix:matrix(r->memory, n, m)];
      [cb commit];
      submit(cb, *r);
      return r;
    }
  }

  BufferPtr fft(const BufferPtr& a, Type, int64_t pre, int64_t n, int64_t post,
                bool inverse) override
  {
    // MPSGraph reads memory that it did not set when the length has a prime
    // factor above 13.
    int64_t rest = n;
    for (int64_t f : {2, 3, 5, 7, 11, 13})
      while (rest % f == 0) rest /= f;
    if (rest != 1) return nullptr;
    if (@available(macOS 14.0, *)) {
      @autoreleasepool {
        NSArray<NSNumber*>* shape = @[ @(post), @(n), @(pre) ];
        MPSGraph* g = [MPSGraph new];
        MPSGraphTensor* x = [g placeholderWithShape:shape
                                           dataType:MPSDataTypeComplexFloat32
                                               name:nil];
        MPSGraphFFTDescriptor* d = [MPSGraphFFTDescriptor descriptor];
        d.inverse = inverse;
        d.scalingMode =
            inverse ? MPSGraphFFTScalingModeSize : MPSGraphFFTScalingModeNone;
        MPSGraphTensor* y = [g fastFourierTransformWithTensor:x
                                                         axes:@[ @1 ]
                                                   descriptor:d
                                                         name:nil];
        auto r = allocate(size_t(pre * n * post) * 8);
        auto data = [&](id<MTLBuffer> b) {
          return [[MPSGraphTensorData alloc]
              initWithMTLBuffer:b
                          shape:shape
                       dataType:MPSDataTypeComplexFloat32];
        };
        MPSCommandBuffer* cb =
            [MPSCommandBuffer commandBufferFromCommandQueue:m_queue];
        [g encodeToCommandBuffer:cb
                           feeds:@{x : data(memory(a))}
                targetOperations:nil
               resultsDictionary:@{y : data(r->memory)}
             executionDescriptor:nil];
        id<MTLCommandBuffer> root = cb.rootCommandBuffer;
        [cb commit];
        submit(root, *r);
        return r;
      }
    }
    return nullptr;
  }
};

}  // namespace

Backend* metalBackend()
{
  static MetalBackend* const b = new MetalBackend;
  return b;
}

}  // namespace gpu
}  // namespace Eigenkleid
