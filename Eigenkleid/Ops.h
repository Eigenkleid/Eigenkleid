// Eigenkleid: operators of Interpreter<Config>: class promotion, broadcasting, matrix algebra, concatenation.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Ops_H
#define Eigenkleid_Ops_H

#include "Array.h"
#include "Config.h"
#include "Int64.h"
#include <algorithm>
#include <cstdio>
#include <string>

namespace Eigenkleid {
namespace internal {

[[noreturn]] inline void raise(const std::string& msg, const std::string& id = "") {
  throw Error(msg, SourceLoc(), id);
}

inline std::string dimsText(const Dims& d) {
  std::string s;
  for (size_t k = 0; k < d.size(); ++k) s += (k ? "x" : "") + std::to_string(d[k]);
  return s;
}

template <typename T>
using Mat = Eigen::Matrix<T, Eigen::Dynamic, Eigen::Dynamic>;

// Data of a as a vector of T: a reference to the storage when the type matches, else a converted copy in tmp.
template <typename T>
const std::vector<T>& asVector(const Array& a, std::vector<T>& tmp) {
  return a.visitArithmetic([&](auto tag) -> const std::vector<T>& {
    using S = decltype(tag);
    if constexpr (std::is_same<S, T>::value) {
      return a.data<T>();
    } else {
      tmp = a.convertedTo<T>();
      return tmp;
    }
  });
}

// Result dimensions of an elementwise operation with implicit expansion.
inline bool broadcastDims(const Dims& a, const Dims& b, Dims& out) {
  size_t n = std::max(a.size(), b.size());
  out.assign(n, 1);
  for (size_t k = 0; k < n; ++k) {
    Eigen::Index x = k < a.size() ? a[k] : 1, y = k < b.size() ? b[k] : 1;
    if (x == y || y == 1)
      out[k] = x;
    else if (x == 1)
      out[k] = y;
    else
      return false;
  }
  if (out != a && out != b) checkSize(out);
  out = normalized(out);
  return true;
}

template <typename R, typename TA, typename TB, typename F>
std::vector<R> broadcast(const std::vector<TA>& A, const Dims& da, const std::vector<TB>& B, const Dims& db, Dims& out,
                         const char* opname, F f) {
  if (da == db) {
    out = da;
    std::vector<R> r(A.size());
    eachPolled(A.size(), [f, to = r.data(), x = A.data(), y = B.data()](size_t k) { to[k] = f(x[k], y[k]); });
    return r;
  }
  if (A.size() == 1 && numelOf(da) == 1) {
    out = db;
    std::vector<R> r(B.size());
    const TA a = A[0];
    eachPolled(B.size(), [f, a, to = r.data(), y = B.data()](size_t k) { to[k] = f(a, y[k]); });
    return r;
  }
  if (B.size() == 1 && numelOf(db) == 1) {
    out = da;
    std::vector<R> r(A.size());
    const TB b = B[0];
    eachPolled(A.size(), [f, b, to = r.data(), x = A.data()](size_t k) { to[k] = f(x[k], b); });
    return r;
  }
  if (!broadcastDims(da, db, out))
    raise(std::string("Arrays have incompatible sizes for this operation '") + opname + "': " + dimsText(da) + " and " +
              dimsText(db),
          "Eigenkleid:sizeDimensionsMustMatch");
  const size_t nd = out.size();
  std::vector<Eigen::Index> sa(nd), sb(nd), sub(nd);
  Eigen::Index stepA = 1, stepB = 1;
  for (size_t k = 0; k < nd; ++k) {
    Eigen::Index x = k < da.size() ? da[k] : 1, y = k < db.size() ? db[k] : 1;
    sa[k] = x == 1 ? 0 : stepA;
    sb[k] = y == 1 ? 0 : stepB;
    stepA *= x;
    stepB *= y;
  }
  std::vector<R> r(static_cast<size_t>(numelOf(out)));
  const Eigen::Index n0 = out[0], a0 = sa[0], b0 = sb[0];
  const TA* pa = A.data();
  const TB* pb = B.data();
  // One line along the first dimension at a time.
  for (size_t k = 0, next = 65536; k < r.size();) {
    for (Eigen::Index i = 0; i < n0; ++i) r[k + size_t(i)] = f(pa[i * a0], pb[i * b0]);
    k += size_t(n0);
    for (size_t d = 1; d < nd; ++d) {
      pa += sa[d];
      pb += sb[d];
      if (++sub[d] < out[d]) break;
      pa -= sa[d] * out[d];
      pb -= sb[d] * out[d];
      sub[d] = 0;
    }
    if (k >= next) {
      pollInterrupt();
      next = k + 65536;
    }
  }
  return r;
}

// x * y with each product rounded before the sum, also where the compiler has a fused multiply-add. The imaginary part
// of a value times its conjugate is then 0.
template <typename R>
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ < 12
EIGENKLEID_TWO_ROUNDINGS
#endif
    std::complex<R> times(const std::complex<R>& x, const std::complex<R>& y) {
  EIGENKLEID_NO_FUSION
  const R a = x.real(), b = x.imag(), c = y.real(), d = y.imag();
  const R re = EIGENKLEID_ROUNDED(a * c) - EIGENKLEID_ROUNDED(b * d);
  const R im = EIGENKLEID_ROUNDED(a * d) + EIGENKLEID_ROUNDED(b * c);
  if (std::isnan(re) && std::isnan(im)) return x * y;  // the rules for infinite parts
  return {re, im};
}
template <typename T>
T product(const T& x, const T& y) {
  if constexpr (is_complex<T>::value)
    return times(x, y);
  else
    return T(x * y);
}

template <typename T>
T powScalar(const T& a, const T& b) {
  if constexpr (is_complex<T>::value) {
    using R = typename T::value_type;
    if (b.imag() == 0 && b.real() == std::floor(b.real()) && std::abs(b.real()) <= 64) {
      int e = int(b.real());
      if (e == 0) return T(1);
      T base = e < 0 ? T(1) / a : a;
      int k = std::abs(e);
      for (; !(k & 1); k >>= 1) base = times(base, base);
      T r = base;
      while (k >>= 1) {
        base = times(base, base);
        if (k & 1) r = times(r, base);
      }
      return r;
    }
    if (a == T(0)) return b.real() > 0 ? T(0) : T(std::numeric_limits<R>::infinity());
    return std::pow(a, b);
  } else {
    return std::pow(a, b);
  }
}

template <typename T>
bool isZero(const T& x) {
  return x == T(0);
}

// Whether all pairs (x, y) have y = s * x with the same s, where s = 2^k or -2^k.
template <typename T>
struct PowerOf2Ratio {
  T s = 0;
  bool holds(const T& x, const T& y) {
    if (s == T(0) && x != T(0)) {
      int e;
      s = y / x;
      if (!std::isfinite(s) || std::abs(std::frexp(s, &e)) != T(0.5)) return false;
    }
    return y == s * x;
  }
  // The factor of complex pairs is real.
  bool holds(const std::complex<T>& x, const std::complex<T>& y) {
    return holds(x.real(), y.real()) && holds(x.imag(), y.imag());
  }
};

template <typename Config>
struct SparseOps;

// The operators of linear algebra, in OpsMatrix.h; a class of its own because it takes long to compile.
template <typename Config>
struct MatrixOps {
  // How the second factor of a product comes from the first one, when that is known.
  enum class Factor { Unknown, Transpose, Adjoint };

  // The reciprocal condition number of the last square matrix that divided, in units of the relative precision. The
  // interpreter sets it to 1 before a division, and warns when it is below 1 after it.
  static double& lastCondition() {
    static thread_local double r = 1;
    return r;
  }
  // The rank of the last matrix that is not square, divided, and did not have full rank; the interpreter sets it to -1
  // before a division.
  static Eigen::Index& lastRank() {
    static thread_local Eigen::Index r = -1;
    return r;
  }
  static Array matmul(const Array& a, const Array& b, Factor factor = Factor::Unknown);
  // out = a' * b or a.' * b for a full matrix a and a column b of the same class, without making the transposed matrix.
  // False when the arguments are not of this kind.
  static bool turnedProduct(const Array& a, const Array& b, bool conjugate, Array& out);

  // A \ B, by LU for square A and least squares otherwise.
  static Array mldivide(const Array& a, const Array& b);

  static Array mrdivide(const Array& a, const Array& b);

  // A^p for a square matrix and an integer p, or through the eigendecomposition otherwise.
  static Array mpower(const Array& a, const Array& b);
};

template <typename Config>
struct Ops : MatrixOps<Config> {
  using Sp = SparseOps<Config>;

  // Class of the result of arithmetic between a and b.
  static ClassId arithClass(const Array& a, const Array& b, const char* opname);

  template <typename T, typename F>
  static Array floatOp(ClassId rc, const Array& a, const Array& b, const char* opname, F f) {
    std::vector<T> ta, tb;
    const std::vector<T>& A = asVector<T>(a, ta);
    const std::vector<T>& B = asVector<T>(b, tb);
    Dims d;
    std::vector<T> r = broadcast<T>(A, a.dims(), B, b.dims(), d, opname, f);
    Array out = Array::make(rc, d, std::move(r), is_complex<T>::value);
    out.narrowComplex();
    return out;
  }

  // An operation of a complex array a with a real array b.
  template <typename T, typename F>
  static Array mixedOp(ClassId rc, const Array& a, const Array& b, const char* opname, F f) {
    using R = typename T::value_type;
    std::vector<T> ta;
    std::vector<R> tb;
    const std::vector<T>& A = asVector<T>(a, ta);
    const std::vector<R>& B = asVector<R>(b, tb);
    Dims d;
    std::vector<T> r = broadcast<T>(A, a.dims(), B, b.dims(), d, opname, f);
    Array out = Array::make(rc, d, std::move(r), true);
    out.narrowComplex();
    return out;
  }

  template <typename F>
  static Array intOp(ClassId rc, const Array& a, const Array& b, const char* opname, F f) {
    std::vector<double> ta, tb;
    const std::vector<double>& A = asVector<double>(a, ta);
    const std::vector<double>& B = asVector<double>(b, tb);
    return withIntType(rc, [&](auto tag) {
      using R = decltype(tag);
      Dims d;
      std::vector<R> r = broadcast<R>(A, a.dims(), B, b.dims(), d, opname,
                                      [f](double x, double y) { return roundSaturate<R>(f(x, y)); });
      return Array::make(rc, d, std::move(r));
    });
  }

  // An operation of class int64 or uint64; f(tag, x, y) gets operands of the result type or double.
  template <typename F>
  static Array int64Op(ClassId rc, const Array& a, const Array& b, const char* opname, F f) {
    const auto run = [&](auto tag) {
      using R = decltype(tag);
      const auto apply = [&](const auto& A, const auto& B) {
        Dims d;
        std::vector<R> r =
            broadcast<R>(A, a.dims(), B, b.dims(), d, opname, [f](auto x, auto y) { return f(R(), x, y); });
        return Array::make(rc, d, std::move(r));
      };
      if (a.is(rc) && b.is(rc)) return apply(a.data<R>(), b.data<R>());
      std::vector<double> t;
      return a.is(rc) ? apply(a.data<R>(), asVector<double>(b, t)) : apply(asVector<double>(a, t), b.data<R>());
    };
    return rc == ClassId::Int64 ? run(int64_t()) : run(uint64_t());
  }

  static Array int64Arithmetic(syntax::Op op, ClassId rc, const Array& a, const Array& b, const char* opname);

  // Calls g(T()) with the storage type of an integer class.
  template <typename G>
  static Array withIntType(ClassId rc, G g) {
    if constexpr (Config::integers) {
      switch (rc) {
        case ClassId::Int8:
          return g(int8_t());
        case ClassId::UInt8:
          return g(uint8_t());
        case ClassId::Int16:
          return g(int16_t());
        case ClassId::UInt16:
          return g(uint16_t());
        case ClassId::Int32:
          return g(int32_t());
        case ClassId::UInt32:
          return g(uint32_t());
        case ClassId::Int64:
          return g(int64_t());
        case ClassId::UInt64:
          return g(uint64_t());
        default:
          break;
      }
    }
    raise("Integer classes are disabled in this build");
  }

  // Calls g(T()) with the floating compute type of an operation of class rc.
  template <typename G>
  static auto withFloatType(ClassId rc, bool cplx, G g) -> decltype(g(double())) {
    if (cplx) {
      if constexpr (Config::complex) {
        if (rc == ClassId::Single) {
          if constexpr (Config::integers) return g(std::complex<float>());
        }
        return g(std::complex<double>());
      } else {
        raise("Complex numbers are disabled in this build");
      }
    }
    if (rc == ClassId::Single) {
      if constexpr (Config::integers) return g(float());
    }
    return g(double());
  }

  static bool needsComplexPower(const Array& a, const Array& b);

  static Array elementwise(syntax::Op op, const Array& a, const Array& b);

  static void checkComparable(const Array& a, const Array& b, const char* opname) {
    for (const Array* x : {&a, &b})
      if (!isArithmeticClass(x->classId()))
        raise(std::string("Operator '") + opname + "' is not supported for operands of type '" + x->className() + "'",
              "Eigenkleid:UndefinedFunction");
  }

  static Array compare(syntax::Op op, const Array& a, const Array& b);

  static void checkNoNaN(const Array& a);

  static Array logicalOp(syntax::Op op, const Array& a, const Array& b);

  // Truth of a condition in if and while: nonempty and all elements nonzero.
  static bool isTrue(const Array& a);

  static void require2D(const Array& a, const Array& b) {
    if (a.ndims() > 2 || b.ndims() > 2) raise("Arguments must be 2-D, or at least one argument must be scalar");
  }

  using MatrixOps<Config>::matmul;
  using MatrixOps<Config>::turnedProduct;
  using MatrixOps<Config>::mldivide;
  using MatrixOps<Config>::mrdivide;
  using MatrixOps<Config>::mpower;

  static Array binary(syntax::Op op, const Array& a, const Array& b);

  static Array negate(const Array& a);

  static Array logicalNot(const Array& a);

  // Transpose of a 2-D array of any class.
  static Array transpose(const Array& a, bool conjugate = false);

  static Array unary(syntax::Op op, const Array& a);

  // ---- class conversion ----

  // Converts an arithmetic array to another arithmetic class, as double(x), int8(x), char(x) and logical(x) do.
  static Array convert(const Array& a, ClassId to);

  // ---- concatenation ----

  static ClassId concatClass(const std::vector<const Array*>& items, bool& cplx);

  // Converts an item of a concatenation to the result class.
  static Array toConcatClass(const Array& a, ClassId rc, bool cplx);

  static std::string numberText(double x) {
    if (std::isnan(x)) return "NaN";
    if (std::isinf(x)) return x > 0 ? "Inf" : "-Inf";
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.5g", x);
    return buf;
  }

  // cat(dim, items...) for dim >= 1 (1-based), with the class rules of concatenation. Empty 0x0 items are skipped.
  static bool skippableEmpty(const Array& a) {
    return a.isEmpty() && std::all_of(a.dims().begin(), a.dims().end(), [](Eigen::Index d) { return d <= 1; });
  }

  // Whether a join leaves out an array although its other dimensions do not agree. Beside arrays with elements, these
  // are also empty matrices such as 0x3; leftOutEmpty() tells the interpreter to warn then.
  static bool leavesOut(const Array& a, ClassId rc, bool elements) {
    if (skippableEmpty(a)) return true;
    if (!elements || !a.isEmpty() || a.ndims() != 2 || !(isArithmeticClass(rc) || rc == ClassId::Cell)) return false;
    return leftOutEmpty() = true;
  }
  static bool& leftOutEmpty() {
    static thread_local bool b = false;
    return b;
  }

  static Array cat(int dim, const std::vector<Array>& in);
};

template <typename Config>
ClassId Ops<Config>::arithClass(const Array& a, const Array& b, const char* opname) {
  ClassId ca = a.classId(), cb = b.classId();
  if (!isArithmeticClass(ca) || !isArithmeticClass(cb)) {
    ClassId bad = isArithmeticClass(ca) ? cb : ca;
    raise(std::string("Operator '") + opname + "' is not supported for operands of type '" + className(bad) + "'",
          "Eigenkleid:UndefinedFunction");
  }
  bool ia = isIntegerClass(ca), ib = isIntegerClass(cb);
  if (ia || ib) {
    if (ia && ib && ca != cb)
      raise("Integers can only be combined with integers of the same class, or scalar doubles",
            "Eigenkleid:mixedClasses");
    if ((ia && b.isComplex()) || (ib && a.isComplex()))
      raise("Complex integer arithmetic is not supported", "Eigenkleid:mixedClasses");
    return ia ? ca : cb;
  }
  if (ca == ClassId::Single || cb == ClassId::Single) return ClassId::Single;
  return ClassId::Double;
}

template <typename Config>
bool Ops<Config>::needsComplexPower(const Array& a, const Array& b) {
  if (a.isComplex() || b.isComplex()) return false;
  std::vector<double> ta, tb;
  const auto& A = asVector<double>(a, ta);
  const auto& B = asVector<double>(b, tb);
  bool negBase = false, fracExp = false;
  for (double x : A) negBase = negBase || x < 0;
  for (double y : B) fracExp = fracExp || y != std::floor(y);
  return negBase && fracExp;
}

template <typename Config>
Array Ops<Config>::int64Arithmetic(syntax::Op op, ClassId rc, const Array& a, const Array& b, const char* opname) {
  using syntax::Op;
  switch (op) {
    case Op::Add:
      return int64Op(rc, a, b, opname, [](auto r, auto x, auto y) { return Exact<decltype(r)>::add(x, y); });
    case Op::Sub:
      return int64Op(rc, a, b, opname, [](auto r, auto x, auto y) { return Exact<decltype(r)>::sub(x, y); });
    case Op::Mul:
    case Op::EMul:
      return int64Op(rc, a, b, opname, [](auto r, auto x, auto y) { return Exact<decltype(r)>::mul(x, y); });
    case Op::Div:
    case Op::EDiv:
      return int64Op(rc, a, b, opname, [](auto r, auto x, auto y) { return Exact<decltype(r)>::div(x, y); });
    case Op::LDiv:
    case Op::ELDiv:
      return int64Op(rc, a, b, opname, [](auto r, auto x, auto y) { return Exact<decltype(r)>::div(y, x); });
    default:
      return int64Op(rc, a, b, opname, [](auto r, auto x, auto y) { return Exact<decltype(r)>::pow(x, y); });
  }
}

template <typename Config>
Array Ops<Config>::elementwise(syntax::Op op, const Array& a, const Array& b) {
  if constexpr (Config::sparse)
    if (a.isSparse() || b.isSparse()) return Sp::elementwise(op, a, b);
  using syntax::Op;
  const char* name = syntax::opName(op);
  ClassId rc = arithClass(a, b, name);
  if constexpr (Config::integers)
    if (is64BitClass(rc)) return int64Arithmetic(op, rc, a, b, name);
  if (isIntegerClass(rc)) {
    switch (op) {
      case Op::Add:
        return intOp(rc, a, b, name, [](double x, double y) { return x + y; });
      case Op::Sub:
        return intOp(rc, a, b, name, [](double x, double y) { return x - y; });
      case Op::Mul:
      case Op::EMul:
        return intOp(rc, a, b, name, [](double x, double y) { return x * y; });
      case Op::Div:
      case Op::EDiv:
        return intOp(rc, a, b, name, [](double x, double y) { return x / y; });
      case Op::LDiv:
      case Op::ELDiv:
        return intOp(rc, a, b, name, [](double x, double y) { return y / x; });
      default: {
        // The power of two integers with a negative exponent is cut to a whole number.
        const bool cut = isIntegerClass(a.classId()) && isIntegerClass(b.classId());
        return intOp(rc, a, b, name,
                     [cut](double x, double y) { return cut && y < 0 && std::abs(x) != 1 ? 0.0 : std::pow(x, y); });
      }
    }
  }
  bool cplx = a.isComplex() || b.isComplex();
  if ((op == Op::EPow || op == Op::Pow) && !cplx && needsComplexPower(a, b)) {
    if constexpr (Config::complex)
      cplx = true;
    else
      raise("Complex numbers are disabled in this build");
  }
  return withFloatType(rc, cplx, [&](auto tag) -> Array {
    using T = decltype(tag);
    if constexpr (is_complex<T>::value) {
      // A real operand acts on each part alone, so that Inf, large values and the sign of zero stay exact.
      using R = typename T::value_type;
      const bool mul = op == Op::Mul || op == Op::EMul, div = op == Op::Div || op == Op::EDiv,
                 left = op == Op::LDiv || op == Op::ELDiv;
      if (!b.isComplex() && (mul || div))
        return mixedOp<T>(rc, a, b, name, [mul](const T& x, R y) {
          return mul ? T(x.real() * y, x.imag() * y) : T(x.real() / y, x.imag() / y);
        });
      if (!a.isComplex() && (mul || left))
        return mixedOp<T>(rc, b, a, name, [mul](const T& x, R y) {
          return mul ? T(x.real() * y, x.imag() * y) : T(x.real() / y, x.imag() / y);
        });
      if (!b.isComplex() && op == Op::Add)
        return mixedOp<T>(rc, a, b, name, [](const T& x, R y) { return T(x.real() + y, x.imag()); });
      if (!b.isComplex() && op == Op::Sub)
        return mixedOp<T>(rc, a, b, name, [](const T& x, R y) { return T(x.real() - y, x.imag()); });
      if (!a.isComplex() && op == Op::Add)
        return mixedOp<T>(rc, b, a, name, [](const T& x, R y) { return T(y + x.real(), x.imag()); });
      if (!a.isComplex() && op == Op::Sub)
        return mixedOp<T>(rc, b, a, name, [](const T& x, R y) { return T(y - x.real(), -x.imag()); });
    }
    switch (op) {
      case Op::Add:
        return floatOp<T>(rc, a, b, name, [](const T& x, const T& y) { return T(x + y); });
      case Op::Sub:
        return floatOp<T>(rc, a, b, name, [](const T& x, const T& y) { return T(x - y); });
      case Op::Mul:
      case Op::EMul:
        return floatOp<T>(rc, a, b, name, [](const T& x, const T& y) { return product(x, y); });
      case Op::Div:
      case Op::EDiv:
        return floatOp<T>(rc, a, b, name, [](const T& x, const T& y) { return T(x / y); });
      case Op::LDiv:
      case Op::ELDiv:
        return floatOp<T>(rc, a, b, name, [](const T& x, const T& y) { return T(y / x); });
      default:
        return floatOp<T>(rc, a, b, name, [](const T& x, const T& y) { return powScalar(x, y); });
    }
  });
}

template <typename Config>
Array Ops<Config>::compare(syntax::Op op, const Array& a, const Array& b) {
  if constexpr (Config::sparse)
    if (a.isSparse() || b.isSparse()) return Sp::elementwise(op, a, b);
  using syntax::Op;
  const char* name = syntax::opName(op);
  checkComparable(a, b, name);
  auto realScalar = [](const Array& x) { return x.numel() == 1 && x.is(ClassId::Double) && !x.isComplex(); };
  if (a.isRange() && realScalar(b)) {
    const internal::RangeStorage& x = a.rangeData();
    const double y = b.scalarDouble();
    std::vector<uint8_t> r(static_cast<size_t>(x.n));
    auto fill = [&](auto test) {
      for (Eigen::Index k = 0; k < x.n; ++k) r[size_t(k)] = test(x.at(k), y);
    };
    if (op == Op::Eq) fill(std::equal_to<double>());
    if (op == Op::Ne) fill(std::not_equal_to<double>());
    if (op == Op::Lt) fill(std::less<double>());
    if (op == Op::Le) fill(std::less_equal<double>());
    if (op == Op::Gt) fill(std::greater<double>());
    if (op == Op::Ge) fill(std::greater_equal<double>());
    return Array::make(ClassId::Logical, a.dims(), std::move(r));
  }
  if (b.isRange() && realScalar(a)) {
    const Op swapped = op == Op::Lt   ? Op::Gt
                       : op == Op::Le ? Op::Ge
                       : op == Op::Gt ? Op::Lt
                       : op == Op::Ge ? Op::Le
                                      : op;
    return compare(swapped, b, a);
  }
  auto run = [&](auto tag) -> Array {
    using T = decltype(tag);
    std::vector<T> ta, tb;
    const std::vector<T>& A = asVector<T>(a, ta);
    const std::vector<T>& B = asVector<T>(b, tb);
    Dims d;
    std::vector<uint8_t> r;
    auto re = [](const T& x) { return std::real(x); };
    switch (op) {
      case Op::Eq:
        r = broadcast<uint8_t>(A, a.dims(), B, b.dims(), d, name, [](const T& x, const T& y) { return x == y; });
        break;
      case Op::Ne:
        r = broadcast<uint8_t>(A, a.dims(), B, b.dims(), d, name, [](const T& x, const T& y) { return x != y; });
        break;
      case Op::Lt:
        r = broadcast<uint8_t>(A, a.dims(), B, b.dims(), d, name,
                               [&](const T& x, const T& y) { return re(x) < re(y); });
        break;
      case Op::Le:
        r = broadcast<uint8_t>(A, a.dims(), B, b.dims(), d, name,
                               [&](const T& x, const T& y) { return re(x) <= re(y); });
        break;
      case Op::Gt:
        r = broadcast<uint8_t>(A, a.dims(), B, b.dims(), d, name,
                               [&](const T& x, const T& y) { return re(x) > re(y); });
        break;
      default:
        r = broadcast<uint8_t>(A, a.dims(), B, b.dims(), d, name,
                               [&](const T& x, const T& y) { return re(x) >= re(y); });
        break;
    }
    return Array::make(ClassId::Logical, d, std::move(r));
  };
  if constexpr (Config::integers)
    if (a.isComplexInteger() || b.isComplexInteger()) {  // exact, by the parts; < and > compare the real parts
      const auto part = [](const Array& x, bool imaginary) {
        if (x.isComplexInteger()) return x.integerPart(imaginary);
        if (!x.isComplex()) return imaginary ? Array::zeros(x.classId(), x.dims()) : x;
        std::vector<double> v;
        for (const auto& z : x.template convertedTo<std::complex<double>>())
          v.push_back(imaginary ? z.imag() : z.real());
        return Array::make(ClassId::Double, x.dims(), std::move(v));
      };
      const Array re = compare(op, part(a, false), part(b, false));
      if (op != Op::Eq && op != Op::Ne) return re;
      return logicalOp(op == Op::Eq ? Op::And : Op::Or, re, compare(op, part(a, true), part(b, true)));
    }
  if (a.isComplex() || b.isComplex()) {
    if constexpr (Config::complex) return run(std::complex<double>());
  }
  if constexpr (Config::integers)
    if (is64BitClass(a.classId()) || is64BitClass(b.classId()))
      return withExactVector(a, [&](const auto& A) {
        return withExactVector(b, [&](const auto& B) {
          Dims d;
          std::vector<uint8_t> r =
              broadcast<uint8_t>(A, a.dims(), B, b.dims(), d, name, [op](auto x, auto y) -> uint8_t {
                const int o = order(x, y);
                switch (op) {
                  case Op::Eq:
                    return o == 0;
                  case Op::Ne:
                    return o != 0;
                  case Op::Lt:
                    return o == -1;
                  case Op::Le:
                    return o == -1 || o == 0;
                  case Op::Gt:
                    return o == 1;
                  default:
                    return o == 0 || o == 1;
                }
              });
          return Array::make(ClassId::Logical, d, std::move(r));
        });
      });
  return run(double());
}

template <typename Config>
void Ops<Config>::checkNoNaN(const Array& a) {
  if constexpr (Config::sparse)
    if (a.isSparse()) return checkNoNaN(Sp::values(a));
  if (!isFloatClass(a.classId())) return;
  std::vector<double> t;
  for (double x : asVector<double>(a, t))
    if (std::isnan(x)) raise("NaN's cannot be converted to logicals", "Eigenkleid:nologicalnan");
}

template <typename Config>
Array Ops<Config>::logicalOp(syntax::Op op, const Array& a, const Array& b) {
  if constexpr (Config::sparse)
    if (a.isSparse() || b.isSparse()) return Sp::elementwise(op, a, b);
  const char* name = syntax::opName(op);
  checkComparable(a, b, name);
  checkNoNaN(a);
  checkNoNaN(b);
  auto truth = [](const Array& x, std::vector<uint8_t>& out) {
    std::vector<double> t;
    if (x.isComplex()) {
      std::vector<std::complex<double>> c;
      for (const auto& z : asVector<std::complex<double>>(x, c)) out.push_back(z != 0.0);
    } else {
      for (double v : asVector<double>(x, t)) out.push_back(v != 0);
    }
  };
  std::vector<uint8_t> A, B;
  truth(a, A);
  truth(b, B);
  Dims d;
  std::vector<uint8_t> r =
      op == syntax::Op::And
          ? broadcast<uint8_t>(A, a.dims(), B, b.dims(), d, name, [](uint8_t x, uint8_t y) { return x && y; })
          : broadcast<uint8_t>(A, a.dims(), B, b.dims(), d, name, [](uint8_t x, uint8_t y) { return x || y; });
  return Array::make(ClassId::Logical, d, std::move(r));
}

template <typename Config>
bool Ops<Config>::isTrue(const Array& a) {
  if constexpr (Config::sparse)
    if (a.isSparse()) return Sp::isTrue(a);
  if (!isArithmeticClass(a.classId())) {
    bool t = false;
    if (const HandleObject* o = arrayObject(a); o && o->truth(t)) return t;
    raise(std::string("Conversion to logical from ") + a.className() + " is not possible",
          "Eigenkleid:invalidConversion");
  }
  if (a.isEmpty()) return false;
  checkNoNaN(a);
  return a.visitAllArithmetic([&](auto tag) {
    using S = decltype(tag);
    for (const S& x : a.data<S>())
      if (isZero(x)) return false;
    return true;
  });
}

template <typename Config>
Array Ops<Config>::binary(syntax::Op op, const Array& a, const Array& b) {
  using syntax::Op;
  for (const Array* x : {&a, &b}) {
    Array out;
    if (x->is(ClassId::Object) && (!x->isEmpty() || arrayObject(*x)) && x->object() &&
        x->object()->binary(op, a, b, out))
      return out;
  }
  switch (op) {
    case Op::Add:
    case Op::Sub:
    case Op::EMul:
    case Op::EDiv:
    case Op::ELDiv:
    case Op::EPow:
      return elementwise(op, a, b);
    case Op::Mul:
      return matmul(a, b);
    case Op::Div:
      return mrdivide(a, b);
    case Op::LDiv:
      return mldivide(a, b);
    case Op::Pow:
      return mpower(a, b);
    case Op::Eq:
    case Op::Ne:
    case Op::Lt:
    case Op::Le:
    case Op::Gt:
    case Op::Ge:
      return compare(op, a, b);
    case Op::And:
    case Op::Or:
      return logicalOp(op, a, b);
    default:
      raise(std::string("Invalid binary operator '") + syntax::opName(op) + "'");
  }
}

template <typename Config>
Array Ops<Config>::negate(const Array& a) {
  if constexpr (Config::sparse)
    if (a.isSparse()) return Sp::negate(a);
  if (!isArithmeticClass(a.classId()))
    raise(std::string("Operator '-' is not supported for operands of type '") + a.className() + "'",
          "Eigenkleid:UndefinedFunction");
  if (isIntegerClass(a.classId())) return elementwise(syntax::Op::Sub, Array::zeros(a.classId(), {1, 1}), a);
  // 0 - x loses the sign of zero.
  const ClassId rc = a.is(ClassId::Single) ? ClassId::Single : ClassId::Double;
  return withFloatType(rc, a.isComplex(), [&](auto tag) -> Array {
    using T = decltype(tag);
    std::vector<T> t;
    const std::vector<T>& v = asVector<T>(a, t);
    std::vector<T> r(v.size());
    for (size_t k = 0; k < v.size(); ++k) r[k] = -v[k];
    Array out = Array::make(rc, a.dims(), std::move(r), is_complex<T>::value);
    out.narrowComplex();
    return out;
  });
}

template <typename Config>
Array Ops<Config>::logicalNot(const Array& a) {
  if constexpr (Config::sparse)
    if (a.isSparse()) return Sp::logicalNot(a);
  if (!isArithmeticClass(a.classId()))
    raise(std::string("Operator '~' is not supported for operands of type '") + a.className() + "'",
          "Eigenkleid:UndefinedFunction");
  checkNoNaN(a);
  std::vector<uint8_t> r(static_cast<size_t>(a.numel()));
  a.visitAllArithmetic([&](auto tag) {
    using S = decltype(tag);
    const auto& d = a.data<S>();
    for (size_t k = 0; k < d.size(); ++k) r[k] = isZero(d[k]);
    return 0;
  });
  return Array::make(ClassId::Logical, a.dims(), std::move(r));
}

template <typename Config>
Array Ops<Config>::transpose(const Array& a, bool conjugate) {
  if constexpr (Config::sparse)
    if (a.isSparse()) return Sp::transpose(a, conjugate);
  if (a.ndims() > 2) raise("Transpose on N-D arrays is not defined. Use PERMUTE instead");
  const Eigen::Index R = a.rows(), C = a.cols();
  // An empty array of objects keeps a sample of its class.
  if (a.is(ClassId::Object) && a.isEmpty() && !a.data<ObjectPtr>().empty())
    return Array::objectsLike(a.object(), {C, R});
  if (a.is(ClassId::Struct)) {
    const StructData& s = a.structData();
    Array out = Array::structArray({C, R}, s.fields);
    StructData& o = out.mutableStruct();
    size_t nf = s.fields.size();
    for (Eigen::Index i = 0; i < R; ++i)
      for (Eigen::Index j = 0; j < C; ++j)
        for (size_t f = 0; f < nf; ++f) o.values[size_t(j + i * C) * nf + f] = s.values[size_t(i + j * R) * nf + f];
    return out;
  }
  Array out;
  if constexpr (Config::integers)
    if (conjugate && a.isComplexInteger())  // conj saturates, as the function does
      return transpose(Array::complexInteger(a.integerPart(false), negate(a.integerPart(true))), false);
  a.visitAllStorage([&](auto tag) {
    using T = decltype(tag);
    const auto& d = a.data<T>();
    std::vector<T> r(d.size());
    for (Eigen::Index i = 0; i < R; ++i)
      for (Eigen::Index j = 0; j < C; ++j) {
        const T& x = d[size_t(i + j * R)];
        if constexpr (std::is_same<T, std::complex<double>>::value || std::is_same<T, std::complex<float>>::value)
          r[size_t(j + i * C)] = conjugate ? std::conj(x) : x;
        else
          r[size_t(j + i * C)] = x;
      }
    out = Array::make(a.classId(), {C, R}, std::move(r), a.isComplex());
    return 0;
  });
  return out;
}

template <typename Config>
Array Ops<Config>::unary(syntax::Op op, const Array& a) {
  using syntax::Op;
  Array out;
  if (a.is(ClassId::Object) && (!a.isEmpty() || arrayObject(a)) && a.object() && a.object()->unary(op, a, out))
    return out;
  switch (op) {
    case Op::Plus:
      if (a.is(ClassId::Logical) || a.is(ClassId::Char)) return Ops::convert(a, ClassId::Double);
      return a;
    case Op::Minus:
      return negate(a);
    case Op::Not:
      return logicalNot(a);
    case Op::CTranspose:
      return transpose(a, true);
    case Op::Transpose:
      return transpose(a, false);
    default:
      raise(std::string("Invalid unary operator '") + syntax::opName(op) + "'");
  }
}

template <typename Config>
Array Ops<Config>::convert(const Array& a, ClassId to) {
  if constexpr (Config::sparse)
    if (a.isSparse()) return Sp::convert(a, to);
  if (a.classId() == to) return a;
  if (to == ClassId::Double && a.is(ClassId::Object) && !a.isEmpty()) {
    std::vector<double> v;
    for (const ObjectPtr& p : a.data<ObjectPtr>())
      if (double n; p && p->numericHandle(n)) v.push_back(n);
    if (v.size() == size_t(a.numel())) return Array::make(ClassId::Double, a.dims(), std::move(v));
  }
  if (!isArithmeticClass(a.classId()) || !isArithmeticClass(to))
    raise(std::string("Conversion to ") + className(to) + " from " + a.className() + " is not possible",
          "Eigenkleid:invalidConversion");
  if (to == ClassId::Logical) {
    if (a.isComplex()) raise("Complex values cannot be converted to logicals", "Eigenkleid:nologicalcomplex");
    checkNoNaN(a);
    std::vector<double> t;
    const auto& d = asVector<double>(a, t);
    std::vector<uint8_t> r(d.size());
    for (size_t k = 0; k < d.size(); ++k) r[k] = d[k] != 0;
    return Array::make(to, a.dims(), std::move(r));
  }
  if (a.isComplexInteger() && to == ClassId::Char) Array::complexIntegerUnsupported();
  const bool cplx = a.isComplex() && to != ClassId::Char;
  Array out;
  if (cplx && isIntegerClass(to)) {
    out = Array::zeros(to, {0, 0}, true).visitComplexInteger([&](auto tag) {
      using T = decltype(tag);
      return Array::make(to, a.dims(), a.convertedTo<T>(), true);
    });
    return out;
  }
  Array::zeros(to, {0, 0}, cplx).visitArithmetic([&](auto tag) {
    using T = decltype(tag);
    out = Array::make(to, a.dims(), a.convertedTo<T>(), cplx);
    return 0;
  });
  return out;
}

template <typename Config>
ClassId Ops<Config>::concatClass(const std::vector<const Array*>& items, bool& cplx) {
  bool anyCell = false, anyStruct = false, anyString = false, anyChar = false, anySingle = false, allLogical = true,
       anyHandle = false;
  ClassId firstInt = ClassId::Double;
  bool haveInt = false;
  cplx = false;
  for (const Array* a : items) {
    ClassId c = a->classId();
    cplx = cplx || a->isComplex();
    anyCell = anyCell || c == ClassId::Cell;
    anyStruct = anyStruct || c == ClassId::Struct;
    anyString = anyString || c == ClassId::String;
    anyChar = anyChar || c == ClassId::Char;
    anySingle = anySingle || c == ClassId::Single;
    anyHandle = anyHandle || c == ClassId::FunctionHandle;
    if (isIntegerClass(c) && !haveInt) {
      haveInt = true;
      firstInt = c;
    }
    if (c != ClassId::Logical) allLogical = false;
  }
  if (anyCell) return ClassId::Cell;
  if (std::any_of(items.begin(), items.end(), [](const Array* a) { return a->is(ClassId::Object); })) {
    for (const Array* a : items)
      if (a->is(ClassId::Object) && !a->data<ObjectPtr>().empty() && !a->object()->prototype())
        raise("Objects of class " + a->className() + " cannot be in an array", "Eigenkleid:class:noArrays");
    // Classes that allow others next to them say themselves what fits.
    const Array* mixed = nullptr;
    std::vector<ObjectPtr> all;
    for (const Array* a : items)
      if (!mixed && a->is(ClassId::Object) && !a->isEmpty() && a->object()->mixes()) mixed = a;
    if (mixed) {
      bool fits = true;
      for (const Array* a : items) {
        fits = fits && (a->isEmpty() || a->is(ClassId::Object));
        if (fits && !a->isEmpty()) all.insert(all.end(), a->data<ObjectPtr>().begin(), a->data<ObjectPtr>().end());
      }
      if (fits && mixed->object()->canJoin(all)) return ClassId::Object;
    }
    for (const Array* a : items)
      for (const Array* b : items)
        if (!a->isEmpty() && !b->isEmpty() &&
            (!a->is(ClassId::Object) || !b->is(ClassId::Object) || a->object()->family() != b->object()->family()))
          raise("Objects of class " + a->className() + " and " + b->className() + " cannot be in one array",
                "Eigenkleid:class:heterogeneousArray");
    if (mixed)
      raise("The classes of the objects do not allow them in one array", "Eigenkleid:class:heterogeneousArray");
    return ClassId::Object;
  }
  if (anyStruct) return ClassId::Struct;
  if (anyHandle) return ClassId::FunctionHandle;
  if (anyString) return ClassId::String;
  if (anyChar) {  // also with integers, as in Octave and RunMat
    for (const Array* a : items)
      if (a->is(ClassId::Logical) && !a->isEmpty())
        raise("Conversion to char from logical is not possible", "Eigenkleid:invalidConversion");
    return ClassId::Char;
  }
  if (haveInt) return firstInt;
  if (anySingle) return ClassId::Single;
  if (allLogical && !items.empty()) return ClassId::Logical;
  return ClassId::Double;
}

template <typename Config>
Array Ops<Config>::toConcatClass(const Array& a, ClassId rc, bool cplx) {
  if (rc == ClassId::Cell) {
    if (a.is(ClassId::Cell)) return a;
    return Array::make(ClassId::Cell, {1, 1}, std::vector<Array>{a});
  }
  if (rc == ClassId::Struct) {
    if (a.is(ClassId::Struct)) return a;
    raise("Concatenation of a struct with a " + std::string(a.className()) + " is not possible");
  }
  if (rc == ClassId::Object) {
    if (a.is(rc)) return a;
    raise("Concatenation of an object with a " + a.className() + " is not possible");
  }
  if (rc == ClassId::FunctionHandle) {
    if (a.is(rc)) return a;
    raise("Concatenation of a function handle with a " + std::string(a.className()) + " is not possible");
  }
  if (rc == ClassId::String) {
    if (a.is(rc)) return a;
    if (a.is(ClassId::Char)) return Array::make(ClassId::String, {1, 1}, std::vector<std::string>{a.text()});
    if constexpr (Config::containers)
      if (a.is(ClassId::Cell)) {  // a comparison with a cell array of texts
        std::vector<std::string> v;
        for (const Array& e : a.template data<Array>()) {
          if (!e.is(ClassId::Char) && !(e.is(ClassId::String) && e.numel() == 1))
            raise("Conversion to string from cell is not possible: an element is not a text");
          v.push_back(e.text());
        }
        return Array::make(ClassId::String, a.dims(), std::move(v));
      }
    if (!isArithmeticClass(a.classId()))
      raise("Conversion to string from " + std::string(a.className()) + " is not possible");
    std::vector<std::string> v;
    std::vector<double> t;
    for (double x : asVector<double>(a, t)) v.push_back(numberText(x));
    return Array::make(ClassId::String, a.dims(), std::move(v));
  }
  if (!isArithmeticClass(a.classId()))
    raise(std::string("Concatenation of a ") + a.className() + " with a " + className(rc) + " is not possible");
  Array c = convert(a, rc);
  if (cplx && !c.isComplex() && isIntegerClass(rc))
    return Array::zeros(rc, {0, 0}, true).visitComplexInteger([&](auto tag) {
      using T = decltype(tag);
      return Array::make(rc, c.dims(), c.convertedTo<T>(), true);
    });
  if (cplx && !c.isComplex() && isFloatClass(rc)) {
    Array out;
    withFloatType(rc, true, [&](auto tag) {
      using T = decltype(tag);
      out = Array::make(rc, c.dims(), c.convertedTo<T>(), true);
      return out;
    });
    return out;
  }
  return c;
}

template <typename Config>
Array Ops<Config>::cat(int dim, const std::vector<Array>& in) {
  for (const Array& a : in)
    if constexpr (Config::sparse)
      if (a.isSparse()) return Sp::cat(dim, in);
  for (const Array& a : in)
    if (a.is(ClassId::Object) && !a.data<ObjectPtr>().empty())
      if (ObjectPtr p = a.object()->concat(in, dim)) return Array::object(p);
  std::vector<const Array*> all;
  all.reserve(in.size());
  for (const Array& a : in) all.push_back(&a);
  bool cplx;
  ClassId rc = concatClass(all, cplx);
  if (rc == ClassId::Object && std::all_of(in.begin(), in.end(), [](const Array& a) { return a.isEmpty(); })) {
    // The size as for numbers; an object that stands for the class goes with the result.
    std::vector<Array> sizes;
    ObjectPtr like;
    for (const Array& a : in) {
      sizes.push_back(Array::zeros(ClassId::Double, a.dims()));
      if (!like && a.is(ClassId::Object) && !a.data<ObjectPtr>().empty()) like = a.object();
    }
    if (like) return Array::objectsLike(like, cat(dim, sizes).dims());
  }
  std::vector<Array> items;
  items.reserve(in.size());
  for (const Array& a : in) {
    if (a.isEmpty() && a.ndims() == 2 && (a.rows() == 0 && a.cols() == 0)) continue;
    if (a.isEmpty() && rc == ClassId::Object && !a.is(rc)) continue;
    items.push_back(toConcatClass(a, rc, cplx));
  }
  if (items.empty()) {
    // Only [] inputs: along dimension 3 and up each one counts as one page.
    if (dim > 2 && in.size() > 1) {
      Dims out(size_t(dim), 1);
      out[0] = out[1] = 0;
      out[size_t(dim - 1)] = Eigen::Index(in.size());
      return rc == ClassId::Struct ? Array::structArray(out, {}) : Array::zeros(rc, out, cplx);
    }
    if (rc == ClassId::Cell) return Array::cell({0, 0});  // [] beside {} is no element
    for (const Array& a : in)
      if (a.isEmpty()) return rc == ClassId::Struct ? a : toConcatClass(a, rc, cplx);  // for structs the first one
    return Array::empty(rc);
  }
  // Empty arrays are skipped when other items have elements: all of them for a char result, else those whose
  // dimensions are all 0 or 1 (1x0, 0x1). They count when the other dimensions of all items agree.
  const auto agree = [&](const Array& a) {
    for (size_t k = 0; k < std::max({size_t(dim), size_t(2), a.dims().size(), items[0].dims().size()}); ++k)
      if (k != size_t(dim - 1) && a.dim(k) != items[0].dim(k)) return false;
    return true;
  };
  if (items.size() > 1 && (rc == ClassId::Char || !std::all_of(items.begin(), items.end(), agree))) {
    std::vector<Array> keep;
    const bool elements = std::any_of(items.begin(), items.end(), [](const Array& a) { return !a.isEmpty(); });
    for (const Array& a : items)
      if (rc == ClassId::Char ? !a.isEmpty() : !leavesOut(a, rc, elements)) keep.push_back(a);
    if (!keep.empty())
      items.swap(keep);
    else if (std::any_of(items.begin(), items.end(), [&](const Array& a) { return a.dims() != items[0].dims(); }))
      return Array::empty(rc);
  }
  if (items.size() == 1) return items[0];
  size_t d = size_t(dim - 1);
  size_t nd = std::max(d + 1, size_t(2));
  for (const Array& a : items) nd = std::max(nd, a.dims().size());
  Dims out(nd, 1);
  for (size_t k = 0; k < nd; ++k) out[k] = items[0].dim(k);
  out[d] = 0;
  for (const Array& a : items) {
    for (size_t k = 0; k < nd; ++k)
      if (k != d && a.dim(k) != out[k])
        raise("Dimensions of arrays being concatenated are not consistent", "Eigenkleid:catenate:dimensionMismatch");
    out[d] += a.dim(d);
  }
  checkSize(out);
  if (rc == ClassId::String) {
    size_t total = 0;
    for (const Array& a : items) checkText(total += a.textSize());
  }
  Eigen::Index pre = 1, post = 1;
  for (size_t k = 0; k < d; ++k) pre *= out[k];
  for (size_t k = d + 1; k < nd; ++k) post *= out[k];
  // The elements of an item are in post runs, and the result takes one run of each item in turn.
  const auto runOf = [&](const Array& a) { return size_t(pre * a.dim(d)); };
  if (rc == ClassId::Struct) {
    if (numelOf(out) == 0) post = 0;
    std::vector<std::string> fields = items[0].structData().fields;
    const size_t nf = fields.size();
    std::vector<size_t> from;  // the place of each field in the elements of each item
    for (const Array& a : items) {
      const StructData& s = a.structData();
      for (const std::string& f : fields) from.push_back(size_t(s.find(f)));
      if (s.fields.size() != nf || std::count(from.end() - std::ptrdiff_t(nf), from.end(), size_t(-1)))
        raise("Concatenation of structures requires the same field names", "Eigenkleid:catenate:structFieldBad");
    }
    Array r = Array::structArray(out, std::move(fields));
    Array* to = r.mutableStruct().values.data();
    for (size_t p = 0; p < size_t(post); ++p)
      for (size_t i = 0; i < items.size(); ++i) {
        const size_t run = runOf(items[i]);
        const Array* s = items[i].structData().values.data() + p * run * nf;
        for (size_t k = 0; k < run; ++k, s += nf)
          for (size_t f = 0; f < nf; ++f) *to++ = s[from[i * nf + f]];
      }
    return r;
  }
  if (numelOf(out) == 0) return Array::zeros(rc, out, items[0].isComplex());
  Array r;
  items[0].visitAllStorage([&](auto tag) {
    using T = decltype(tag);
    std::vector<std::pair<const T*, size_t>> parts;  // no pointer for a range, whose elements stay not stored
    parts.reserve(items.size());
    for (const Array& a : items) parts.emplace_back(a.isRange() ? nullptr : a.template data<T>().data(), runOf(a));
    std::vector<T> v;
    v.reserve(size_t(numelOf(out)));
    for (Eigen::Index p = 0; p < post; ++p)
      for (size_t i = 0; i < parts.size(); ++i) {
        auto& [next, run] = parts[i];
        if (run == 0) continue;
        if constexpr (std::is_same<T, double>::value)
          if (!next) {
            const RangeStorage& range = items[i].rangeData();
            for (size_t k = 0; k < run; ++k) v.push_back(range.at(p * Eigen::Index(run) + Eigen::Index(k)));
            continue;
          }
        if (run == 1)
          v.push_back(*next);
        else
          v.insert(v.end(), next, next + run);
        next += run;
      }
    r = Array::make(rc, out, std::move(v), items[0].isComplex());
    return 0;
  });
  return r;
}

}  // namespace internal
}  // namespace Eigenkleid

#include "OpsMatrix.h"
#include "Sparse.h"

#endif
