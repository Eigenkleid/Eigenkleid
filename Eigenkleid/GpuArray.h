// Eigenkleid: gpuArray values; operations with floating-point values run on the GPU, all others on the CPU.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_GpuArray_H
#define Eigenkleid_GpuArray_H

#include "Gpu.h"
#include "Indexing.h"
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace Eigenkleid {
namespace gpu {

// The backend for an operation that needs one.
inline Backend& device() {
  Backend* const b = backend();
  if (!b) internal::raise("No supported GPU device is available", "Eigenkleid:gpuDevice:noDevice");
  return *b;
}

}  // namespace gpu

namespace internal {

template <typename Config>
struct GpuArrayObject : HandleObject {
  using O = Ops<Config>;
  using Self = GpuArrayObject;

  ClassId cls = ClassId::Double;
  bool cplx = false, sparse = false;
  Dims dims{0, 0};

  explicit GpuArrayObject(Array a)
      : cls(a.classId()), cplx(a.isComplex()), sparse(a.isSparse()), dims(a.dims()), m_host(std::move(a)) {
    m_onHost = true;
  }
  GpuArrayObject(ClassId c, bool isComplex, Dims d, gpu::BufferPtr b)
      : cls(c), cplx(isComplex), dims(std::move(d)), m_device(std::move(b)) {}
  explicit GpuArrayObject(gpu::SparsePtr s) : cplx(gpu::isComplex(s->type)), sparse(true), dims{s->rows, s->cols} {
    m_matrix[cplx] = std::move(s);
  }

  static bool canHold(const Array& a) { return isArithmeticClass(a.classId()); }
  static Array wrap(Array a) { return Array::object(std::make_shared<Self>(std::move(a))); }
  static Array wrap(ClassId c, bool isComplex, Dims d, gpu::BufferPtr b) {
    return Array::object(std::make_shared<Self>(c, isComplex, normalized(std::move(d)), std::move(b)));
  }
  static Array wrap(gpu::SparsePtr s) { return Array::object(std::make_shared<Self>(std::move(s))); }
  // The gpuArray in a value, or null.
  static const Self* of(const Array& a) {
    if (!a.is(ClassId::Object) || a.data<ObjectPtr>().size() != 1) return nullptr;
    return dynamic_cast<const Self*>(a.object().get());
  }
  // The value on the CPU; other values stay as they are.
  static Array host(const Array& a) {
    const Self* g = of(a);
    return g ? g->host() : a;
  }

  gpu::Type type() const { return typeOn(cls, cplx); }
  // The type on the device for a value of a class; double values are single there without double precision.
  static gpu::Type typeOn(ClassId c, bool isComplex) {
    if (c == ClassId::Logical) return gpu::Type::Logical;
    if (c == ClassId::Double && gpu::backend() && gpu::device().supportsDouble())
      return isComplex ? gpu::Type::ComplexDouble : gpu::Type::Double;
    return isComplex ? gpu::Type::ComplexSingle : gpu::Type::Single;
  }
  Array host() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_onHost) {
      const size_t n = size_t(numelOf(dims));
      auto copy = [&](auto tag) {
        using T = decltype(tag);
        std::vector<T> v(n);
        if (n) m_device->read(v.data(), n * sizeof(T));
        m_host = Array::make(cls, dims, std::move(v), is_complex<T>::value);
      };
      auto copySparse = [&](auto tag) {
        using T = decltype(tag);
        const gpu::Sparse& s = *m_matrix[cplx];
        Eigen::SparseMatrix<T, Eigen::RowMajor, int32_t> m(s.rows, s.cols);
        m.resizeNonZeros(s.count);
        s.starts->read(m.outerIndexPtr(), size_t(s.rows + 1) * sizeof(int32_t));
        if (s.count) s.columns->read(m.innerIndexPtr(), size_t(s.count) * sizeof(int32_t));
        if (s.count) s.values->read(m.valuePtr(), size_t(s.count) * sizeof(T));
        m_host = Array::sparse(cls, SparseStorage<T>(m));
      };
      if (sparse && cplx)
        copySparse(std::complex<double>());
      else if (sparse)
        copySparse(double());
      else if (cls == ClassId::Logical)
        copy(uint8_t());
      else if (cls == ClassId::Double && cplx)
        copy(std::complex<double>());
      else if (cls == ClassId::Double)
        copy(double());
      else if (cplx)
        copy(std::complex<float>());
      else
        copy(float());
      m_onHost = true;
    }
    return m_host;
  }
  bool onDevice() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_device || m_matrix[0] || m_matrix[1];
  }
  bool onHost() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_onHost;
  }
  // Copies an array to the device now, when the device computes with its class. One value stays on the CPU, because
  // operations take it as a parameter.
  void upload() const {
    gpu::Backend* b = gpu::backend();
    if (!b || !onHost() || numelOf(dims) <= 1) return;
    if (sparse && cls == ClassId::Double && b->supportsDouble())
      matrix(*b, cplx);
    else if (!sparse &&
             (cls == ClassId::Single || cls == ClassId::Logical || (cls == ClassId::Double && b->supportsDouble())))
      device(*b);
  }
  // The values on the device; for double arrays only when it supports them.
  gpu::BufferPtr device(gpu::Backend& b) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_device) m_device = send(b, m_host);
    return m_device;
  }
  static gpu::BufferPtr send(gpu::Backend& b, const Array& a) {
    if (a.is(ClassId::Logical)) return b.upload(a.data<uint8_t>().data(), a.data<uint8_t>().size());
    auto copy = [&](auto tag) {
      std::vector<decltype(tag)> t;
      const auto& v = asVector<decltype(tag)>(a, t);
      return b.upload(v.data(), v.size() * sizeof v[0]);
    };
    const bool dbl = gpu::isDouble(typeOn(a.classId(), false));
    if (a.isComplex()) return dbl ? copy(std::complex<double>()) : copy(std::complex<float>());
    return dbl ? copy(double()) : copy(float());
  }
  // A sparse array on the device, with real or complex values; null when the device cannot use it.
  gpu::SparsePtr matrix(gpu::Backend& b, bool complexValues) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    gpu::SparsePtr& kept = m_matrix[complexValues];
    constexpr Eigen::Index limit = std::numeric_limits<int32_t>::max();
    if (kept || dims[0] >= limit || dims[1] >= limit) return kept;
    if (complexValues && m_matrix[0]) {
      gpu::Sparse s = *m_matrix[0];
      gpu::Operand x, zero;
      x.buffer = s.values;
      x.type = s.type;
      x.stride = {1};
      zero.type = s.type;
      s.type = gpu::Type::ComplexDouble;
      if (s.count) s.values = b.elementwise("complex", s.type, {s.count}, {x, zero});
      return kept = b.sparse(s, false);
    }
    if (m_host.nnz() >= limit) return kept;
    auto make = [&](auto tag) {
      using T = decltype(tag);
      const Eigen::SparseMatrix<T, Eigen::RowMajor, int32_t> m(SparseOps<Config>::template storageAs<T>(m_host));
      gpu::Sparse s;
      s.type = typeOn(ClassId::Double, complexValues);
      s.rows = m.rows();
      s.cols = m.cols();
      s.count = m.nonZeros();
      s.starts = b.upload(m.outerIndexPtr(), size_t(s.rows + 1) * sizeof(int32_t));
      s.columns = b.upload(m.innerIndexPtr(), size_t(s.count) * sizeof(int32_t));
      s.values = b.upload(m.valuePtr(), size_t(s.count) * sizeof(T));
      kept = b.sparse(s, false);
    };
    if (complexValues)
      make(std::complex<double>());
    else
      make(double());
    return kept;
  }
  // The transpose of a sparse array. It is kept, because a loop often needs it again.
  Array transposed(bool conjugate) const {
    conjugate = conjugate && cplx;
    auto find = [&] {
      std::lock_guard<std::mutex> lock(m_mutex);
      return m_transposed[conjugate];
    };
    Array r = find();
    if (of(r)) return r;
    if (cls == ClassId::Double && onDevice()) {
      const gpu::SparsePtr m = matrix(gpu::device(), cplx);
      const gpu::SparsePtr t = m && m->count ? gpu::device().transpose(m, conjugate) : nullptr;
      if (t) r = wrap(t);
    }
    if (!of(r)) r = wrap(O::unary(conjugate ? syntax::Op::CTranspose : syntax::Op::Transpose, host()));
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_transposed[conjugate] = r;
  }
  // The same values with other dimensions.
  Array reshaped(Dims d) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_device) return wrap(cls, cplx, std::move(d), m_device);
    Array a = m_host;
    a.reshape(std::move(d));
    return wrap(std::move(a));
  }
  // Takes the value out of a, without a copy when no other value shares it.
  static Array take(Array& a) {
    ObjectPtr p = a.object();
    a = Array();
    const Self* g = static_cast<const Self*>(p.get());
    Array h = g->host();
    if (p.use_count() == 1) g->m_host = Array();
    return h;
  }

  Dims size() const override { return dims; }
  std::string className() const override { return "gpuArray"; }
  bool isA(const std::string& n) const override {
    return n == "gpuArray" || (n == "numeric" && isNumericClass(cls)) || (n == "float" && isFloatClass(cls)) ||
           (n == "integer" && isIntegerClass(cls));
  }
  bool compared(Array& out) const override { return out = host(), true; }
  bool shown(Array& out) const override { return out = host(), true; }
  void bytes(std::string& s) const override { serialize(host(), s); }
  Ptr select(const std::vector<Subscript>& subs) const override {
    if (subs.size() == 1 && subs[0].all && !sparse) return reshaped({numelOf(dims), 1}).object();
    return std::make_shared<Self>(Indexing<Config>::index(host(), subs));
  }
  Ptr ported(const std::function<Array(const Array&)>&) const override {
    return std::const_pointer_cast<HandleObject>(shared_from_this());
  }

 private:
  mutable std::mutex m_mutex;
  mutable Array m_host;
  mutable bool m_onHost = false;
  mutable gpu::BufferPtr m_device;
  mutable gpu::SparsePtr m_matrix[2];
  mutable Array m_transposed[2];
};

// Chooses the device or the CPU for each operator and function with a gpuArray argument.
template <typename Config>
struct GpuDispatch {
  using G = GpuArrayObject<Config>;
  using O = Ops<Config>;
  using Values = std::vector<Array>;
  using Op = syntax::Op;

  static bool is(const Array& a) { return G::of(a) != nullptr; }
  static bool any(const Values& a) { return std::any_of(a.begin(), a.end(), is); }

  // ---- device operations ----

  // A value that the device can use, or a scalar; false when the operation must run on the CPU.
  static bool operand(gpu::Backend& b, const Array& a, const Dims& out, gpu::Operand& r);
  static bool elementwise(const std::string& op, gpu::Type result, const Dims& out, const Values& in, Array& r);
  static Array made(gpu::Type t, const Dims& d, gpu::BufferPtr b) {
    const ClassId c = t == gpu::Type::Logical ? ClassId::Logical : gpu::isDouble(t) ? ClassId::Double : ClassId::Single;
    return G::wrap(c, gpu::isComplex(t), d, std::move(b));
  }
  static const Dims& dimsOf(const Array& a) { return a.dims(); }
  static ClassId classOf(const Array& a) {
    const G* g = G::of(a);
    return g ? g->cls : a.classId();
  }
  static bool isComplex(const Array& a) {
    const G* g = G::of(a);
    return g ? g->cplx : a.isComplex();
  }
  static bool isSparse(const Array& a) {
    const G* g = G::of(a);
    return g ? g->sparse : a.isSparse();
  }
  static bool isSingle(const Array& a) { return classOf(a) == ClassId::Single; }
  // True for a double value when the device computes with double precision.
  static bool isDeviceDouble(const Array& a) {
    return classOf(a) == ClassId::Double && !isSparse(a) && gpu::isDouble(G::typeOn(ClassId::Double, false));
  }
  static bool isDeviceFloat(const Array& a) { return isSingle(a) || isDeviceDouble(a); }
  static bool deviceLogical(const Array& a) {
    const G* g = G::of(a);
    return g && g->cls == ClassId::Logical && g->onDevice();
  }
  // True when a test holds for an element; it waits for the device.
  static bool holds(const std::string& test, const Values& in, const Dims& d) {
    Array t;
    if (!elementwise(test, gpu::Type::Logical, d, in, t)) return true;
    gpu::Backend& b = gpu::device();
    gpu::BufferPtr r = b.reduce("any", G::of(t)->device(b), gpu::Type::Logical, gpu::Type::Logical, 1, numelOf(d), 1);
    uint8_t found = 0;
    r->read(&found, 1);
    return found != 0;
  }

  static bool isReal(const Array& a) { return !isComplex(a); }
  static bool arithmetic(const Array& a, const Array& b) {
    auto ok = [](const Array& x) {
      const ClassId c = classOf(x);
      return !isSparse(x) && (c == ClassId::Single || c == ClassId::Double || c == ClassId::Logical);
    };
    return ok(a) && ok(b) && (isDeviceFloat(a) || isDeviceFloat(b));
  }
  // The type of a result in single or double precision.
  static gpu::Type floatType(bool cplx, bool single) {
    return G::typeOn(single ? ClassId::Single : ClassId::Double, cplx);
  }

  static bool binaryOnDevice(Op op, const Array& a, const Array& b, Array& r);

  // Comparisons have the results of double precision: a double scalar moves to the next single value.
  static bool compare(Op op, const Array& a, const Array& b, const Dims& d, Array& r);

  static bool multiply(const Array& a, const Array& b, Array& r);
  // The product of two sparse matrices, or of a sparse and a dense one, with double values.
  static bool multiplySparse(const Array& a, const Array& b, Array& r);
  // An operation with a scalar, or without one, that keeps the pattern of the sparse array a.
  static bool sparseValues(const std::string& op, bool cplx, const Array& a, const Array* scalar, Array& r);

  static bool transpose(const Array& a, bool conjugate, Array& r) {
    if (a.ndims() != 2) return false;
    return permute(a, {1, 0}, conjugate, r);
  }
  static bool permute(const Array& a, const std::vector<size_t>& order, bool conjugate, Array& r);

  static bool unaryOnDevice(const std::string& name, const Array& a, Array& r);

  // The 0-based dimension in an argument, or -1 when the argument is something else.
  static int dimension(const Array& x) {
    if (is(x) || !isFloatClass(x.classId()) || x.numel() != 1 || x.isSparse() || x.isComplex()) return -1;
    const double d = x.template elementAs<double>(0);
    return d >= 1 && d <= 64 && d == std::floor(d) ? int(d) - 1 : -1;
  }
  static int firstDimension(const Array& a) {
    for (size_t k = 0; k < a.dims().size(); ++k)
      if (a.dim(k) != 1) return int(k);
    return 0;
  }

  static bool reduceOnDevice(const std::string& name, const Values& a, Array& r);

  static bool nnz(const Array& a, Array& r);
  // The values of a sparse array that is on the device already, or null.
  static gpu::SparsePtr sparseOnDevice(const Array& a) {
    const G* g = G::of(a);
    if (!g || !g->sparse || g->cls != ClassId::Double || !g->onDevice()) return nullptr;
    const gpu::SparsePtr m = g->matrix(gpu::device(), g->cplx);
    return m && m->count ? m : nullptr;
  }
  static bool addSparse(const Array& a, const Array& b, bool subtract, Array& r);
  // The sum of the values, or of their magnitudes, in each row or column (dim 0 or 1) as a dense array.
  static bool sumSparse(const Array& a, int dim, bool magnitudes, Array& r);
  // The 1-norm or the infinity norm of a sparse matrix.
  static bool normSparse(const Values& a, Array& r);
  static bool fullSparse(const Array& a, Array& r);
  // Tests of the class, which need no values.
  static bool classQuery(const std::string& name, const Array& a, bool& r);

  static bool fft(const Values& a, bool inverse, Array& r);
  static Eigen::Index dimension1(const Array& n) {
    return n.numel() == 1 && isFloatClass(n.classId()) ? Eigen::Index(n.template elementAs<double>(0)) : -1;
  }

  // ---- operators ----

  static Array binary(Op op, const Array& a, const Array& b) {
    Array r;
    if (binaryOnDevice(op, a, b, r)) return r;
    return G::wrap(O::binary(op, G::host(a), G::host(b)));
  }
  static Array unary(Op op, const Array& a);

  // ---- functions ----

  enum class Kind { Raw, Query, Map };
  // Raw functions get the gpuArray itself; queries get CPU values and return CPU values.
  static Kind kindOf(const std::string& name);

  static const std::unordered_set<std::string>& creators() {
    static const std::unordered_set<std::string> names = {"zeros", "ones", "eye", "rand", "randn", "randi",
                                                          "Inf",   "inf",  "NaN", "nan",  "true",  "false"};
    return names;
  }
  // Takes the class name "gpuArray" from the end of the arguments of a function that makes an array.
  static bool takesDevice(const std::string& name, Values& a) {
    if (a.empty() || !(a.back().is(ClassId::Char) || a.back().is(ClassId::String)) || !creators().count(name) ||
        a.back().text() != "gpuArray")
      return false;
    a.pop_back();
    return true;
  }

  // Runs a function on the device; false when the CPU must do it.
  static bool call(const std::string& name, const Values& a, int nargout, Values& out);
  static bool solvable(const Array& a, const Array& b);
  static bool solve(const Array& a, const Array& b, Array& r);
  static bool plainDouble(const Array& a) { return classOf(a) == ClassId::Double; }
  static bool permutation(const Array& a, const Array& p, Array& r);
  static bool reshape(const Values& a, Array& r);
};

template <typename Config>
bool GpuDispatch<Config>::operand(gpu::Backend& b, const Array& a, const Dims& out, gpu::Operand& r) {
  const G* g = G::of(a);
  const ClassId c = g ? g->cls : a.classId();
  if (g ? g->sparse : a.isSparse()) return false;
  if (c != ClassId::Single && c != ClassId::Double && c != ClassId::Logical) return false;
  const Dims& d = g ? g->dims : a.dims();
  const bool cplx = g ? g->cplx : a.isComplex();
  if (numelOf(d) == 1 && !(g && g->onDevice())) {
    r.type = G::typeOn(c == ClassId::Logical ? ClassId::Single : c, cplx);
    r.value = G::host(a).template elementAs<std::complex<double>>(0);
    return true;
  }
  r.type = G::typeOn(c, cplx);
  r.buffer = g && (c != ClassId::Double || gpu::isDouble(r.type)) ? g->device(b) : G::send(b, G::host(a));
  int64_t step = 1;
  for (size_t k = 0; k < out.size(); ++k) {
    const Eigen::Index n = k < d.size() ? d[k] : 1;
    r.stride.push_back(n == 1 ? 0 : step);
    step *= n;
  }
  return true;
}

template <typename Config>
bool GpuDispatch<Config>::elementwise(const std::string& op, gpu::Type result, const Dims& out, const Values& in,
                                      Array& r) {
  gpu::Backend& b = gpu::device();
  std::vector<gpu::Operand> args(in.size());
  std::vector<gpu::Type> types;
  for (size_t k = 0; k < in.size(); ++k) {
    if (!operand(b, in[k], out, args[k])) return false;
    types.push_back(args[k].type);
  }
  if (!b.has(op, types)) return false;
  r = made(result, out, b.elementwise(op, result, std::vector<int64_t>(out.begin(), out.end()), args));
  return true;
}

template <typename Config>
bool GpuDispatch<Config>::binaryOnDevice(Op op, const Array& a, const Array& b, Array& r) {
  if (!gpu::backend()) return false;
  auto onDevice = [](const Array& x) { return is(x) && G::of(x)->onDevice(); };
  if (a.isScalar() && b.isScalar() && !onDevice(a) && !onDevice(b)) return false;
  Dims d;
  const bool cplx = isComplex(a) || isComplex(b);
  switch (op) {
    case Op::Mul:
      if (!a.isScalar() && !b.isScalar()) return multiply(a, b, r);
      op = Op::EMul;
      break;
    case Op::Div:
      if (!b.isScalar()) {
        const auto wrapped = [](const Array& x) { return is(x) ? x : G::wrap(x); };
        Array p, q, x;
        return a.cols() == b.cols() && solvable(b, a) && transpose(wrapped(b), false, p) &&
               transpose(wrapped(a), false, q) && solve(p, q, x) && transpose(x, false, r);
      }
      op = Op::EDiv;
      break;
    case Op::LDiv:
      if (!a.isScalar()) return a.rows() == b.rows() && solvable(a, b) && solve(a, b, r);
      op = Op::ELDiv;
      break;
    case Op::Pow:
      if (!a.isScalar() || !b.isScalar()) return false;
      op = Op::EPow;
      break;
    default:
      break;
  }
  if (!broadcastDims(a.dims(), b.dims(), d) || numelOf(d) == 0) return false;
  if ((op == Op::EMul || op == Op::EDiv) && isSparse(a) != isSparse(b)) {
    const bool first = isSparse(a);
    const Array &s = first ? a : b, &x = first ? b : a;
    if (!x.isScalar() || classOf(x) != ClassId::Double || (op == Op::EDiv && !first)) return false;
    // The zeros stay zeros, except in S * Inf and S / 0.
    const Array zero = Array::scalar(0), value = G::host(x);
    return SparseOps<Config>::isZeroScalar(O::binary(op, zero, value)) &&
           sparseValues(op == Op::EMul ? "mul" : "div", cplx, s, &value, r);
  }
  if ((op == Op::Add || op == Op::Sub) && isSparse(a) && isSparse(b)) return addSparse(a, b, op == Op::Sub, r);
  if ((op == Op::Add || op == Op::Sub) && isSparse(a) != isSparse(b) && a.dims() == b.dims()) {
    Array t;
    return fullSparse(isSparse(a) ? a : b, t) && binaryOnDevice(op, isSparse(a) ? t : a, isSparse(a) ? b : t, r);
  }
  const bool single = isSingle(a) || isSingle(b);
  const gpu::Type type = floatType(cplx, single);
  switch (op) {
    case Op::Add:
      return arithmetic(a, b) && elementwise("add", type, d, {a, b}, r);
    case Op::Sub:
      return arithmetic(a, b) && elementwise("sub", type, d, {a, b}, r);
    case Op::EMul:
      return arithmetic(a, b) && elementwise("mul", type, d, {a, b}, r);
    case Op::EDiv:
      return arithmetic(a, b) && elementwise("div", type, d, {a, b}, r);
    case Op::ELDiv:
      return arithmetic(a, b) && elementwise("div", type, d, {b, a}, r);
    case Op::EPow:
      if (!arithmetic(a, b)) return false;
      if (b.isScalar() && !isComplex(b)) {
        const double p = G::host(b).template elementAs<double>(0);
        if (p == 1) return elementwise("add", type, d, {a, Array::scalar(0)}, r);
        if (p == 2) return elementwise("square", type, d, {a}, r);
      }
      if (cplx || holds("badpow", {a, b}, d)) return false;
      return elementwise("pow", floatType(false, single), d, {a, b}, r);
    case Op::Eq:
    case Op::Ne:
    case Op::Lt:
    case Op::Le:
    case Op::Gt:
    case Op::Ge:
      return compare(op, a, b, d, r);
    case Op::And:
    case Op::Or:
      if (classOf(a) != ClassId::Logical || classOf(b) != ClassId::Logical || !(deviceLogical(a) || deviceLogical(b)))
        return false;
      return elementwise(op == Op::And ? "and" : "or", gpu::Type::Logical, d, {a, b}, r);
    default:
      return false;
  }
}

template <typename Config>
bool GpuDispatch<Config>::compare(Op op, const Array& a, const Array& b, const Dims& d, Array& r) {
  if (!(isDeviceFloat(a) || isDeviceFloat(b) || deviceLogical(a) || deviceLogical(b))) return false;
  Values in{a, b};
  const bool cplx = isComplex(a) || isComplex(b);
  // With double precision on the device, only a scalar next to single values is worth the way below.
  auto native = [&](const Array& x, const Array& other) {
    return isDeviceDouble(x) && (!isSingle(other) || !x.isScalar() || cplx);
  };
  for (int k = 0; k < 2; ++k) {
    const ClassId c = classOf(in[size_t(k)]);
    if (c == ClassId::Single || c == ClassId::Logical || native(in[size_t(k)], in[size_t(1 - k)])) continue;
    if (c != ClassId::Double || !in[size_t(k)].isScalar() || cplx) return false;
    const double x = G::host(in[size_t(k)]).template elementAs<double>(0);
    if (std::isfinite(x) && std::abs(x) > double(std::numeric_limits<float>::max())) return false;
    const float f = float(x);
    const bool exact = double(f) == x || std::isnan(x), equality = op == Op::Eq || op == Op::Ne;
    in[size_t(k)] =
        Array::make(ClassId::Single, Dims{1, 1},
                    std::vector<float>{exact || !equality ? f : std::numeric_limits<float>::quiet_NaN()}, false);
    if (exact || equality) continue;
    // y < x becomes y <= f when f < x, and y < f when f > x; the same holds for the other operators.
    const bool below = double(f) < x, less = (op == Op::Lt || op == Op::Le) == (k == 1);
    const bool orEqual = below == less;
    op = (op == Op::Lt || op == Op::Le) ? (orEqual ? Op::Le : Op::Lt) : (orEqual ? Op::Ge : Op::Gt);
  }
  if (cplx && op != Op::Eq && op != Op::Ne) return false;
  const char* name = op == Op::Eq   ? "eq"
                     : op == Op::Ne ? "ne"
                     : op == Op::Lt ? "lt"
                     : op == Op::Le ? "le"
                     : op == Op::Gt ? "gt"
                                    : "ge";
  return elementwise(name, gpu::Type::Logical, d, in, r);
}

template <typename Config>
bool GpuDispatch<Config>::multiply(const Array& a, const Array& b, Array& r) {
  if (isSparse(a) || isSparse(b)) return multiplySparse(a, b, r);
  if (!arithmetic(a, b) || a.ndims() > 2 || b.ndims() > 2 || a.cols() != b.rows()) return false;
  const Eigen::Index m = a.rows(), k = a.cols(), n = b.cols();
  if (m == 0 || k == 0 || n == 0) return false;
  gpu::Backend& dev = gpu::device();
  const Dims d{m, n};
  checkSize(d);
  const bool single = isSingle(a) || isSingle(b);
  const gpu::Type real = floatType(false, single), cplx = floatType(true, single);
  const ClassId cls = single ? ClassId::Single : ClassId::Double;
  if (isComplex(a) && isComplex(b) && dev.has("multiply", {cplx, cplx})) {
    auto matrix = [&](const Array& x) {
      const G* g = G::of(x);
      if (g && g->cls == cls) return g->device(dev);
      Array t;
      elementwise("id", cplx, x.dims(), {x}, t);
      return G::of(t)->device(dev);
    };
    return r = made(cplx, d, dev.multiply(matrix(a), matrix(b), cplx, m, k, n)), true;
  }
  // Real parts of a matrix; other complex products are sums of real ones.
  auto parts = [&](const Array& x) {
    std::vector<gpu::BufferPtr> p;
    const char* names[] = {"real", "imag"};
    for (int i = 0; i < (isComplex(x) ? 2 : 1); ++i) {
      const G* g = G::of(x);
      if (isReal(x) && g && g->cls == cls) {
        p.push_back(g->device(dev));
        continue;
      }
      Array t;
      elementwise(isReal(x) ? "id" : names[i], real, x.dims(), {x}, t);
      p.push_back(G::of(t)->device(dev));
    }
    return p;
  };
  const auto A = parts(a), B = parts(b);
  auto product = [&](size_t i, size_t j) { return made(real, d, dev.multiply(A[i], B[j], real, m, k, n)); };
  Array re = product(0, 0), im;
  if (A.size() == 1 && B.size() == 1) return r = re, true;
  if (A.size() == 2 && B.size() == 2) {
    Array t;
    elementwise("sub", real, d, {re, product(1, 1)}, t);
    re = t;
    elementwise("add", real, d, {product(0, 1), product(1, 0)}, im);
  } else {
    im = A.size() == 2 ? product(1, 0) : product(0, 1);
  }
  return elementwise("complex", cplx, d, {re, im}, r);
}

// True when the device can solve a full square system with the matrix a and the other array b.
template <typename Config>
bool GpuDispatch<Config>::solvable(const Array& a, const Array& b) {
  return !isSparse(a) && !isSparse(b) && arithmetic(a, b) && a.ndims() == 2 && b.ndims() == 2 && a.rows() == a.cols() &&
         !a.isEmpty() && !b.isEmpty() &&
         gpu::device().has("solve", {floatType(isComplex(a) || isComplex(b), isSingle(a) || isSingle(b))});
}

// The solution of a * r = b; it sets the condition number for the warning of the interpreter.
template <typename Config>
bool GpuDispatch<Config>::solve(const Array& a, const Array& b, Array& r) {
  gpu::Backend& dev = gpu::device();
  const bool single = isSingle(a) || isSingle(b);
  const gpu::Type type = floatType(isComplex(a) || isComplex(b), single);
  auto matrix = [&](const Array& x) {
    const G* g = G::of(x);
    if (g && g->cls != ClassId::Logical && g->cplx == gpu::isComplex(type) && isSingle(x) == single)
      return g->device(dev);
    Array t;
    if (gpu::isComplex(type) && isReal(x))
      elementwise("complex", type, x.dims(), {x, Array::scalar(0)}, t);
    else
      elementwise("id", type, x.dims(), {x}, t);
    return G::of(t)->device(dev);
  };
  double rcond = 1;
  const gpu::BufferPtr x = dev.solve(matrix(a), matrix(b), type, a.rows(), b.cols(), rcond);
  if (!x) return false;
  O::lastCondition() =
      rcond / (single ? double(std::numeric_limits<float>::epsilon()) : std::numeric_limits<double>::epsilon());
  return r = made(type, b.dims(), x), true;
}

template <typename Config>
bool GpuDispatch<Config>::multiplySparse(const Array& a, const Array& b, Array& r) {
  const Array &s = isSparse(a) ? a : b, &x = isSparse(a) ? b : a;
  const bool both = isSparse(a) && isSparse(b);
  if (!(both || isDeviceDouble(x)) || !gpu::device().supportsDouble() || a.ndims() > 2 || b.ndims() > 2 ||
      a.cols() != b.rows() || a.isEmpty() || b.isEmpty())
    return false;
  const Array m = is(s) ? s : G::wrap(s);
  if (both) {
    gpu::Backend& dev = gpu::device();
    const Array n = is(x) ? x : G::wrap(x);
    const bool cplx = isComplex(a) || isComplex(b);
    const gpu::SparsePtr p = G::of(m)->matrix(dev, cplx), q = G::of(n)->matrix(dev, cplx);
    if (!p || !q || p->count == 0 || q->count == 0) return false;
    const gpu::SparsePtr y = dev.multiply(p, q);
    return y && (r = G::wrap(y), true);
  }
  if (isSparse(b)) {
    // X * S = (S.' * X.').'
    Array t, y;
    return transpose(is(x) ? x : G::wrap(x), false, t) && multiplySparse(G::of(m)->transposed(false), t, y) &&
           transpose(y, false, r);
  }
  gpu::Backend& dev = gpu::device();
  const Dims d{a.rows(), b.cols()};
  checkSize(d);
  const bool cplx = isComplex(a) || isComplex(b);
  const gpu::Type type = floatType(cplx, false);
  const gpu::SparsePtr matrix = G::of(m)->matrix(dev, cplx);
  if (!matrix) return false;
  Array y = is(x) ? x : G::wrap(x);
  if (isComplex(x) != cplx && !elementwise("complex", type, x.dims(), {x, Array::scalar(0)}, y)) return false;
  return r = made(type, d, dev.multiply(matrix, G::of(y)->device(dev), b.cols())), true;
}

template <typename Config>
bool GpuDispatch<Config>::sparseValues(const std::string& op, bool cplx, const Array& a, const Array* scalar,
                                       Array& r) {
  gpu::Backend& b = gpu::device();
  if (!is(a) || !b.supportsDouble() || classOf(a) != ClassId::Double || a.isEmpty()) return false;
  const gpu::SparsePtr m = G::of(a)->matrix(b, isComplex(a));
  if (!m || m->count == 0) return false;
  std::vector<gpu::Operand> in(1);
  in[0].buffer = m->values;
  in[0].type = m->type;
  in[0].stride = {1};
  std::vector<gpu::Type> types = {m->type};
  if (scalar) {
    in.emplace_back();
    if (!operand(b, *scalar, Dims{m->count}, in[1])) return false;
    types.push_back(in[1].type);
  }
  if (!b.has(op, types)) return false;
  gpu::Sparse s = *m;
  s.type = floatType(cplx, false);
  s.values = b.elementwise(op, s.type, {s.count}, in);
  const gpu::SparsePtr y = b.sparse(s, true);
  return y && (r = G::wrap(y), true);
}

template <typename Config>
bool GpuDispatch<Config>::permute(const Array& a, const std::vector<size_t>& order, bool conjugate, Array& r) {
  const G* g = G::of(a);
  if (!gpu::backend() || !g || !(isDeviceFloat(a) || deviceLogical(a)) || a.isEmpty()) return false;
  gpu::Operand x;
  x.type = g->type();
  x.buffer = g->device(gpu::device());
  Dims d;
  for (size_t k : order) {
    int64_t step = 1;
    for (size_t j = 0; j < k; ++j) step *= a.dim(j);
    d.push_back(a.dim(k));
    x.stride.push_back(step);
  }
  r = made(x.type, d,
           gpu::device().elementwise(conjugate && g->cplx ? "conj" : "id", x.type,
                                     std::vector<int64_t>(d.begin(), d.end()), {x}));
  return true;
}

template <typename Config>
bool GpuDispatch<Config>::unaryOnDevice(const std::string& name, const Array& a, Array& r) {
  struct Rule {
    const char *op, *invalid;  // invalid: a test for values with a complex result
    bool real, logical;
  };
  static const std::unordered_map<std::string, Rule> rules = {{"uminus", {"neg", "", false, false}},
                                                              {"conj", {"conj", "", false, false}},
                                                              {"real", {"real", "", true, false}},
                                                              {"imag", {"imag", "", true, false}},
                                                              {"abs", {"abs", "", true, false}},
                                                              {"angle", {"angle", "", true, false}},
                                                              {"exp", {"exp", "", false, false}},
                                                              {"log", {"log", "negative", false, false}},
                                                              {"log2", {"log2", "negative", false, false}},
                                                              {"log10", {"log10", "negative", false, false}},
                                                              {"sqrt", {"sqrt", "negative", false, false}},
                                                              {"sin", {"sin", "", false, false}},
                                                              {"cos", {"cos", "", false, false}},
                                                              {"tan", {"tan", "", false, false}},
                                                              {"sinh", {"sinh", "", false, false}},
                                                              {"cosh", {"cosh", "", false, false}},
                                                              {"tanh", {"tanh", "", false, false}},
                                                              {"asin", {"asin", "outsideOne", false, false}},
                                                              {"acos", {"acos", "outsideOne", false, false}},
                                                              {"atan", {"atan", "", false, false}},
                                                              {"asinh", {"asinh", "", false, false}},
                                                              {"acosh", {"acosh", "belowOne", false, false}},
                                                              {"atanh", {"atanh", "outsideOne", false, false}},
                                                              {"floor", {"floor", "", false, false}},
                                                              {"ceil", {"ceil", "", false, false}},
                                                              {"fix", {"fix", "", false, false}},
                                                              {"round", {"round", "", false, false}},
                                                              {"sign", {"sign", "", false, false}},
                                                              {"isnan", {"isnan", "", false, true}},
                                                              {"isinf", {"isinf", "", false, true}},
                                                              {"isfinite", {"isfinite", "", false, true}}};
  if (!gpu::backend() || a.isEmpty()) return false;
  if (name == "not") return deviceLogical(a) && elementwise("not", gpu::Type::Logical, a.dims(), {a}, r);
  auto rule = rules.find(name);
  if (rule == rules.end()) return false;
  const Rule& f = rule->second;
  if (isSparse(a)) {
    static const std::unordered_set<std::string> keepZero = {"uminus", "conj",  "real", "imag", "abs",
                                                             "round",  "floor", "ceil", "fix",  "sign"};
    return keepZero.count(name) && sparseValues(f.op, isComplex(a) && !f.real, a, nullptr, r);
  }
  if (!isDeviceFloat(a)) return false;
  if (!gpu::device().has(f.op, {floatType(isComplex(a), isSingle(a))})) return false;
  if (*f.invalid && holds(f.invalid, {a}, a.dims())) return false;
  return elementwise(f.op, f.logical ? gpu::Type::Logical : floatType(isComplex(a) && !f.real, isSingle(a)), a.dims(),
                     {a}, r);
}

template <typename Config>
bool GpuDispatch<Config>::reduceOnDevice(const std::string& name, const Values& a, Array& r) {
  const Array& x = a[0];
  const bool test = name == "any" || name == "all", order = name == "max" || name == "min";
  if (!gpu::backend() || !is(x) || x.isEmpty() || !(isDeviceFloat(x) || (test && deviceLogical(x)))) return false;
  if (order && isComplex(x)) return false;
  int dim = firstDimension(x);
  const size_t at = order ? 2 : 1;
  if (order && a.size() == 2) return false;
  if (order && a.size() == 3 && !(is(a[1]) ? a[1].isEmpty() : a[1].isEmpty() && isArithmeticClass(a[1].classId())))
    return false;
  if (a.size() > at + 1) return false;
  Dims out = x.dims();
  int64_t pre = 1, n = 1, post = 1;
  const bool all = a.size() > at && a[at].is(ClassId::Char) && a[at].text() == "all";
  if (all) {
    n = x.numel();
    out = {1, 1};
  } else {
    if (a.size() > at && (dim = dimension(a[at])) < 0) return false;
    if (size_t(dim) >= out.size()) return false;
    for (int k = 0; k < dim; ++k) pre *= out[size_t(k)];
    n = out[size_t(dim)];
    for (size_t k = size_t(dim) + 1; k < out.size(); ++k) post *= out[k];
    out[size_t(dim)] = 1;
  }
  gpu::Backend& b = gpu::device();
  const G* g = G::of(x);
  const gpu::Type t = test ? gpu::Type::Logical : g->type();
  r = made(t, out, b.reduce(name == "mean" ? "sum" : name, g->device(b), g->type(), t, pre, n, post));
  if (name == "mean") {
    Array m;
    elementwise("div", t, out, {r, Array::scalar(double(n))}, m);
    r = m;
  }
  return true;
}

template <typename Config>
bool GpuDispatch<Config>::nnz(const Array& a, Array& r) {
  if (isSparse(a) && G::of(a)->onDevice()) {
    gpu::Backend& b = gpu::device();
    return r = G::wrap(Array::scalar(double(G::of(a)->matrix(b, isComplex(a))->count))), true;
  }
  if (!gpu::backend() || !gpu::device().supportsDouble() || a.isEmpty() || !(isDeviceFloat(a) || deviceLogical(a)))
    return false;
  Array t = a;
  if (classOf(a) != ClassId::Logical && !elementwise("ne", gpu::Type::Logical, a.dims(), {a, Array::scalar(0)}, t))
    return false;
  gpu::Backend& b = gpu::device();
  double n = 0;
  b.reduce("sum", G::of(t)->device(b), gpu::Type::Logical, gpu::Type::Double, 1, a.numel(), 1)->read(&n, sizeof n);
  return r = G::wrap(Array::scalar(n)), true;
}

template <typename Config>
bool GpuDispatch<Config>::addSparse(const Array& a, const Array& b, bool subtract, Array& r) {
  if (a.dims() != b.dims() || classOf(a) != ClassId::Double || classOf(b) != ClassId::Double ||
      !(sparseOnDevice(a) || sparseOnDevice(b)))
    return false;
  gpu::Backend& dev = gpu::device();
  const Array x = is(a) ? a : G::wrap(a), y = is(b) ? b : G::wrap(b);
  const bool cplx = isComplex(a) || isComplex(b);
  const gpu::SparsePtr p = G::of(x)->matrix(dev, cplx), q = G::of(y)->matrix(dev, cplx);
  if (!p || !q || p->count == 0 || q->count == 0) return false;
  const gpu::SparsePtr s = dev.add(p, q, subtract);
  return s && (r = G::wrap(s), true);
}

template <typename Config>
bool GpuDispatch<Config>::sumSparse(const Array& a, int dim, bool magnitudes, Array& r) {
  gpu::SparsePtr m = sparseOnDevice(a);
  if (!m) return false;
  gpu::Backend& b = gpu::device();
  if (magnitudes) {
    gpu::Operand x;
    x.buffer = m->values;
    x.type = m->type;
    x.stride = {1};
    gpu::Sparse s = *m;
    s.type = gpu::Type::Double;
    s.values = b.elementwise("abs", s.type, {s.count}, {x});
    m = b.sparse(s, false);
  }
  if (m && dim == 0) m = b.transpose(m, false);
  if (!m) return false;
  // The product with a vector of ones.
  gpu::Operand one;
  one.type = m->type;
  one.value = 1;
  const gpu::BufferPtr y = b.multiply(m, b.elementwise("id", m->type, {m->cols}, {one}), 1);
  r = made(m->type, dim == 0 ? Dims{1, a.cols()} : Dims{a.rows(), 1}, y);
  return true;
}

template <typename Config>
bool GpuDispatch<Config>::normSparse(const Values& a, Array& r) {
  const Array& p = a[1];
  if (a[0].rows() == 1 || a[0].cols() == 1 || is(p) || p.isSparse()) return false;
  bool columns = false;
  if (p.is(ClassId::Double) && p.numel() == 1 && !p.isComplex()) {
    const double x = p.template elementAs<double>(0);
    columns = x == 1;
    if (!columns && x != std::numeric_limits<double>::infinity()) return false;
  } else if (!(p.is(ClassId::Char) || p.is(ClassId::String)) || !(p.text() == "inf" || p.text() == "Inf")) {
    return false;
  }
  Array s;
  if (!sumSparse(a[0], columns ? 0 : 1, true, s)) return false;
  // The largest value leaves out NaN, but the norm is NaN then.
  if (holds("isnan", {s}, s.dims())) return r = G::wrap(Array::scalar(std::numeric_limits<double>::quiet_NaN())), true;
  return reduceOnDevice("max", {s}, r);
}

template <typename Config>
bool GpuDispatch<Config>::fullSparse(const Array& a, Array& r) {
  if (!is(a) || !gpu::backend() || !gpu::device().supportsDouble() || classOf(a) != ClassId::Double || a.isEmpty())
    return false;
  checkSize(a.dims());
  gpu::Backend& b = gpu::device();
  const gpu::SparsePtr m = G::of(a)->matrix(b, isComplex(a));
  const gpu::BufferPtr y = m && m->count ? b.full(m) : nullptr;
  return y && (r = made(m->type, a.dims(), y), true);
}

template <typename Config>
bool GpuDispatch<Config>::classQuery(const std::string& name, const Array& a, bool& r) {
  const ClassId c = classOf(a);
  if (name == "isreal")
    r = !isComplex(a);
  else if (name == "issparse")
    r = isSparse(a);
  else if (name == "isnumeric")
    r = isNumericClass(c);
  else if (name == "isfloat")
    r = isFloatClass(c);
  else if (name == "isinteger")
    r = isIntegerClass(c);
  else if (name == "islogical")
    r = c == ClassId::Logical;
  else if (name == "ischar")
    r = c == ClassId::Char;
  else if (name == "iscell" || name == "isstruct" || name == "isstring")
    r = false;
  else
    return false;
  return true;
}

template <typename Config>
bool GpuDispatch<Config>::fft(const Values& a, bool inverse, Array& r) {
  const Array& x = a[0];
  if (!gpu::backend() || !is(x) || !isDeviceFloat(x) || x.isEmpty() || a.size() > 3) return false;
  const int dim = a.size() == 3 ? dimension(a[2]) : firstDimension(x);
  if (dim < 0 || size_t(dim) >= x.dims().size()) return false;
  if (a.size() > 1 && !is(a[1]) && !a[1].isEmpty() && dimension1(a[1]) != x.dim(size_t(dim))) return false;
  if (a.size() > 1 && is(a[1])) return false;
  Array z = x;
  const gpu::Type type = floatType(true, isSingle(x));
  if (!isComplex(x) && !elementwise("complex", type, x.dims(), {x, Array::scalar(0)}, z)) return false;
  int64_t pre = 1, post = 1;
  for (int k = 0; k < dim; ++k) pre *= x.dim(size_t(k));
  for (size_t k = size_t(dim) + 1; k < x.dims().size(); ++k) post *= x.dim(k);
  gpu::Backend& b = gpu::device();
  gpu::BufferPtr y = b.fft(G::of(z)->device(b), type, pre, x.dim(size_t(dim)), post, inverse);
  if (!y) return false;
  r = made(type, x.dims(), y);
  return true;
}

template <typename Config>
Array GpuDispatch<Config>::unary(Op op, const Array& a) {
  Array r;
  if (op == Op::Plus && classOf(a) != ClassId::Logical) return a;
  if (op == Op::Minus && unaryOnDevice("uminus", a, r)) return r;
  if (op == Op::Not && unaryOnDevice("not", a, r)) return r;
  if ((op == Op::Transpose || op == Op::CTranspose) && isSparse(a)) return G::of(a)->transposed(op == Op::CTranspose);
  if ((op == Op::Transpose || op == Op::CTranspose) && transpose(a, op == Op::CTranspose, r)) return r;
  return G::wrap(O::unary(op, G::host(a)));
}

template <typename Config>
typename GpuDispatch<Config>::Kind GpuDispatch<Config>::kindOf(const std::string& name) {
  static const std::unordered_set<std::string> raw = {"class",          "isa",         "isobject",
                                                      "gather",         "gpuArray",    "existsOnGPU",
                                                      "el_gpuplace",    "cell2struct", "struct",
                                                      "cell",           "cellfun",     "structfun",
                                                      "feval",          "builtin",     "deal",
                                                      "setfield",       "getfield",    "isfield",
                                                      "size",           "numel",       "ndims",
                                                      "length",         "isempty",     "isscalar",
                                                      "isvector",       "isrow",       "iscolumn",
                                                      "ismatrix",       "isvalid",     "classUnderlying",
                                                      "underlyingType", "wait",        "reset",
                                                      "pagefun",        "gputimeit",   "isUnderlyingType",
                                                      "subsasgn",       "subsref",     "parfeval",
                                                      "send",           "spmdSend",    "labSend",
                                                      "spmdBroadcast",  "assignin",    "labBroadcast",
                                                      "onCleanup",      "dictionary",  "containers.Map",
                                                      "insert",         "put",         "parfevalOnAll",
                                                      "gcat",           "spmdCat",     "gop",
                                                      "spmdReduce",     "table",       "validateattributes",
                                                      "func2str",       "timeit"};
  static const std::unordered_set<std::string> maps = {"isnan",   "isinf",     "isfinite", "ismember",
                                                       "isspace", "ismissing", "isstrprop"};
  if (raw.count(name) || name.compare(0, 9, "parallel.") == 0) return Kind::Raw;
  if (name.compare(0, 6, "mustBe") == 0) return Kind::Query;
  if (name.compare(0, 2, "is") == 0 && !maps.count(name)) return Kind::Query;
  return Kind::Map;
}

template <typename Config>
bool GpuDispatch<Config>::call(const std::string& name, const Values& a, int nargout, Values& out) {
  static const std::unordered_map<std::string, Op> operators = {
      {"plus", Op::Add},     {"minus", Op::Sub},     {"mtimes", Op::Mul},    {"times", Op::EMul}, {"mrdivide", Op::Div},
      {"rdivide", Op::EDiv}, {"mldivide", Op::LDiv}, {"ldivide", Op::ELDiv}, {"mpower", Op::Pow}, {"power", Op::EPow},
      {"eq", Op::Eq},        {"ne", Op::Ne},         {"lt", Op::Lt},         {"le", Op::Le},      {"gt", Op::Gt},
      {"ge", Op::Ge},        {"and", Op::And},       {"or", Op::Or}};
  if (nargout > 1 || a.empty()) return false;
  Array r;
  auto op = operators.find(name);
  bool done = false;
  if (bool query; a.size() == 1 && classQuery(name, a[0], query)) {
    out = {Array::logical(query)};
    return true;
  }
  if (a.size() == 2 && op != operators.end()) {
    done = binaryOnDevice(op->second, a[0], a[1], r);
  } else if (a.size() == 1 && (name == "transpose" || name == "ctranspose")) {
    done = transpose(a[0], name[0] == 'c', r);
  } else if (a.size() == 1 && ((name == "single" && isSingle(a[0])) || (name == "double" && plainDouble(a[0])) ||
                               (name == "full" && !isSparse(a[0])) || (name == "logical" && deviceLogical(a[0])))) {
    r = a[0];
    done = true;
  } else if (a.size() == 1 && ((name == "single" && (deviceLogical(a[0]) || isDeviceDouble(a[0]))) ||
                               (name == "double" && (deviceLogical(a[0]) || isSingle(a[0])) && gpu::backend() &&
                                gpu::device().supportsDouble()))) {
    done = !a[0].isEmpty() && elementwise("id", floatType(isComplex(a[0]), name == "single"), a[0].dims(), a, r);
  } else if (name == "sum" && !a.empty() && a.size() <= 2 && isSparse(a[0]) && a[0].rows() != 1 &&
             (a.size() == 1 || dimension(a[1]) == 0 || dimension(a[1]) == 1)) {
    done = sumSparse(a[0], a.size() == 1 ? 0 : dimension(a[1]), false, r);
    if (done) r = G::wrap(SparseOps<Config>::fromDense(G::host(r)));
  } else if (name == "sum" || name == "prod" || name == "mean" || name == "any" || name == "all" ||
             ((name == "max" || name == "min") && a.size() != 2)) {
    done = reduceOnDevice(name, a, r);
  } else if (a.size() == 2 && (name == "max" || name == "min" || name == "atan2" || name == "hypot")) {
    Dims d;
    done = gpu::backend() && arithmetic(a[0], a[1]) && isReal(a[0]) && isReal(a[1]) &&
           broadcastDims(a[0].dims(), a[1].dims(), d) && numelOf(d) > 0 &&
           elementwise(name, floatType(false, isSingle(a[0]) || isSingle(a[1])), d, a, r);
  } else if (name == "complex" && a.size() == 2 && gpu::backend()) {
    Dims d;
    done = arithmetic(a[0], a[1]) && isReal(a[0]) && isReal(a[1]) && broadcastDims(a[0].dims(), a[1].dims(), d) &&
           (d == a[0].dims() || d == a[1].dims()) && numelOf(d) > 0 &&
           (a[0].dims() == a[1].dims() || a[0].isScalar() || a[1].isScalar()) &&
           elementwise("complex", floatType(true, isSingle(a[0]) || isSingle(a[1])), d, a, r);
  } else if (name == "nnz" && a.size() == 1) {
    done = nnz(a[0], r);
  } else if (name == "full" && a.size() == 1 && isSparse(a[0])) {
    done = fullSparse(a[0], r);
  } else if (name == "norm" && a.size() == 2 && isSparse(a[0])) {
    done = normSparse(a, r);
  } else if (const gpu::SparsePtr m = name == "allfinite" && a.size() == 1 ? sparseOnDevice(a[0]) : nullptr) {
    done = unaryOnDevice("isfinite", made(m->type, {Eigen::Index(m->count), 1}, m->values), r) &&
           reduceOnDevice("all", {r, Array::chars("all")}, r);
  } else if (name == "allfinite" && a.size() == 1 && isSparse(a[0])) {
    r = G::wrap(Array::logical(SparseOps<Config>::allFinite(G::host(a[0]))));
    done = true;
  } else if (name == "allfinite" && a.size() == 1 && isDeviceFloat(a[0])) {
    done = unaryOnDevice("isfinite", a[0], r) && reduceOnDevice("all", {r, Array::chars("all")}, r);
  } else if (name == "fft" || name == "ifft") {
    done = fft(a, name[0] == 'i', r);
  } else if (name == "permute" && a.size() == 2 && !is(a[1]) && isFloatClass(a[1].classId())) {
    done = permutation(a[0], a[1], r);
  } else if (name == "reshape" && is(a[0])) {
    done = reshape(a, r);
  } else if (a.size() == 1) {
    done = unaryOnDevice(name, a[0], r);
  }
  if (done) out = {r};
  return done;
}

template <typename Config>
bool GpuDispatch<Config>::permutation(const Array& a, const Array& p, Array& r) {
  std::vector<size_t> order;
  for (double x : p.template convertedTo<double>()) {
    if (!(x >= 1 && x <= 8) || x != std::floor(x)) return false;
    order.push_back(size_t(x) - 1);
  }
  std::vector<size_t> sorted = order;
  std::sort(sorted.begin(), sorted.end());
  for (size_t k = 0; k < sorted.size(); ++k)
    if (sorted[k] != k) return false;
  return order.size() >= a.dims().size() && permute(a, order, false, r);
}

template <typename Config>
bool GpuDispatch<Config>::reshape(const Values& a, Array& r) {
  Dims d;
  int open = -1;
  const Eigen::Index total = a[0].numel();
  if (isSparse(a[0])) return false;
  auto add = [&](double x) {
    if (!(x >= 0) || x != std::floor(x) || x > 9e15) return false;
    d.push_back(Eigen::Index(x));
    return true;
  };
  for (size_t k = 1; k < a.size(); ++k) {
    if (is(a[k]) || !isArithmeticClass(a[k].classId()) || a[k].isComplex()) return false;
    if (a.size() > 2 && a[k].isEmpty()) {
      if (open >= 0) return false;
      open = int(d.size());
      d.push_back(1);
    } else if (a.size() > 2 && a[k].numel() != 1) {
      return false;
    } else {
      for (double x : a[k].template convertedTo<double>())
        if (!add(x)) return false;
    }
  }
  if (d.size() < 2) return false;
  if (open >= 0) {
    const Eigen::Index known = numelOf(d);
    if (known == 0 || total % known) return false;
    d[size_t(open)] = total / known;
  }
  if (numelOf(d) != total) return false;
  r = G::of(a[0])->reshaped(normalized(d));
  return true;
}

}  // namespace internal
}  // namespace Eigenkleid

#endif
