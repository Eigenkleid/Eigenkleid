// Eigenkleid: builtins for math: elementwise functions and random numbers.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryMath_H
#define Eigenkleid_LibraryMath_H

#include <numeric>
#include <random>

#include "Random.h"

#include "SpecialFunctions.h"

namespace Eigenkleid {
namespace internal {

template <typename Config>
struct MathHelpers {
  using O = Ops<Config>;

  template <typename T>
  static bool isNaN(const T& v) {
    if constexpr (is_complex<T>::value)
      return std::isnan(v.real()) || std::isnan(v.imag());
    else
      return std::isnan(double(v));
  }

  // Applies f to every element in floating point; integer, logical and char inputs become double.
  template <typename F>
  static Array map(const Array& a, const char* name, F f, bool toComplex = false) {
    if (!isArithmeticClass(a.classId()))
      raise(std::string("Undefined function '") + name + "' for input arguments of type '" + a.className() + "'",
            "Eigenkleid:UndefinedFunction");
    ClassId rc = a.is(ClassId::Single) ? ClassId::Single : ClassId::Double;
    bool cplx = a.isComplex() || toComplex;
    return O::withFloatType(rc, cplx, [&](auto tag) -> Array {
      using T = decltype(tag);
      std::vector<T> t;
      const auto& v = asVector<T>(a, t);
      std::vector<T> r(v.size());
      eachPolled(v.size(), [f, to = r.data(), x = v.data()](size_t k) { to[k] = f(x[k]); });
      Array out = Array::make(rc, a.dims(), std::move(r), is_complex<T>::value);
      out.narrowComplex();
      return out;
    });
  }

  // Applies f to a real result; for complex input f receives the complex value.
  template <typename F>
  static Array mapReal(const Array& a, const char* name, F f) {
    if (!isArithmeticClass(a.classId()))
      raise(std::string("Undefined function '") + name + "' for input arguments of type '" + a.className() + "'",
            "Eigenkleid:UndefinedFunction");
    ClassId rc = a.is(ClassId::Single) ? ClassId::Single : ClassId::Double;
    return O::withFloatType(rc, a.isComplex(), [&](auto tag) -> Array {
      using T = decltype(tag);
      using R = typename real_of<T>::type;
      std::vector<T> t;
      const auto& v = asVector<T>(a, t);
      std::vector<R> r(v.size());
      eachPolled(v.size(), [f, to = r.data(), x = v.data()](size_t k) { to[k] = R(f(x[k])); });
      return Array::make(rc, a.dims(), std::move(r));
    });
  }

  // Reduction along dim (0-based) with f(acc, x) over elements of type T into R.
  template <typename T, typename R, typename F>
  static std::vector<R> reduce(const std::vector<T>& v, const Dims& d, size_t dim, R init, F f, Dims& out) {
    out = d;
    while (out.size() <= dim) out.push_back(1);
    Eigen::Index n = out[dim];
    out[dim] = 1;
    Eigen::Index pre = 1, post = 1;
    for (size_t k = 0; k < dim; ++k) pre *= out[k];
    for (size_t k = dim + 1; k < out.size(); ++k) post *= out[k];
    checkSize(out);
    std::vector<R> r(static_cast<size_t>(pre * post), init);
    if (r.empty()) {
      out = normalized(out);
      return r;
    }
    for (Eigen::Index p = 0; p < post; ++p)
      for (Eigen::Index j = 0; j < n; ++j)
        for (Eigen::Index i = 0; i < pre; ++i) {
          R& acc = r[size_t(i + p * pre)];
          acc = f(acc, v[size_t(i + j * pre + p * pre * n)]);
        }
    out = normalized(out);
    return r;
  }

  // Sums along dim. More than 32 values are added in halves, so the rounding error grows with log(n) and not with n.
  // Ref: Higham, SIAM J. Sci. Comput. 14 (1993) 783. https://doi.org/10.1137/0914050
  template <typename T>
  static std::vector<T> pairwiseSum(const std::vector<T>& v, const Dims& d, size_t dim, bool omitNan, Dims& out) {
    out = d;
    while (out.size() <= dim) out.push_back(1);
    const Eigen::Index n = out[dim];
    out[dim] = 1;
    Eigen::Index pre = 1, post = 1;
    for (size_t k = 0; k < dim; ++k) pre *= out[k];
    for (size_t k = dim + 1; k < out.size(); ++k) post *= out[k];
    checkSize(out);
    std::vector<T> r(static_cast<size_t>(pre * post), T(0));
    if (r.empty()) {
      out = normalized(out);
      return r;
    }
    // Adds the terms from, ..., to - 1 to the sums at s; work has space for one more set of sums at each level.
    std::vector<T> work;
    const Eigen::Index large = 65536 / std::max<Eigen::Index>(pre, 1);
    auto add = [&](auto& self, const T* x, Eigen::Index from, Eigen::Index to, T* s, size_t level) -> void {
      if (to - from <= 32) {
        for (Eigen::Index j = from; j < to; ++j)
          for (Eigen::Index i = 0; i < pre; ++i) {
            const T& e = x[i + j * pre];
            if (!omitNan || !isNaN(e)) s[i] += e;
          }
        return;
      }
      const Eigen::Index middle = from + (to - from) / 2;
      self(self, x, from, middle, s, level + 1);
      T* half = work.data() + level * size_t(pre);
      std::fill(half, half + pre, T(0));
      self(self, x, middle, to, half, level + 1);
      for (Eigen::Index i = 0; i < pre; ++i) s[i] += half[i];
    };
    // The same for many terms, with polls.
    auto addMany = [&](auto& self, const T* x, Eigen::Index from, Eigen::Index to, T* s, size_t level) -> void {
      if (to - from <= std::max<Eigen::Index>(large, 32)) return add(add, x, from, to, s, level);
      pollInterrupt();
      const Eigen::Index middle = from + (to - from) / 2;
      self(self, x, from, middle, s, level + 1);
      T* half = work.data() + level * size_t(pre);
      std::fill(half, half + pre, T(0));
      self(self, x, middle, to, half, level + 1);
      for (Eigen::Index i = 0; i < pre; ++i) s[i] += half[i];
    };
    size_t levels = 0;
    for (Eigen::Index k = n; k > 32; k = (k + 1) / 2) ++levels;
    work.resize(levels * size_t(pre));
    for (Eigen::Index p = 0; p < post; ++p) addMany(addMany, v.data() + p * pre * n, 0, n, r.data() + p * pre, 0);
    out = normalized(out);
    return r;
  }

  // Cumulative operation along dim.
  template <typename T, typename F>
  static std::vector<T> cumulate(const std::vector<T>& v, const Dims& d, size_t dim, F f) {
    Eigen::Index n = dim < d.size() ? d[dim] : 1, pre = 1, post = 1;
    for (size_t k = 0; k < dim && k < d.size(); ++k) pre *= d[k];
    for (size_t k = dim + 1; k < d.size(); ++k) post *= d[k];
    std::vector<T> r = v;
    if (r.empty()) return r;
    if (pre == 1) {  // a running value in a register is faster
      for (auto at = r.begin(); at != r.end(); at += n)
        // Each block begins with the last value of the one before.
        for (Eigen::Index k = 0; k + 1 < n || k == 0; k += 65536, pollInterrupt())
          std::partial_sum(at + k, at + std::min(n, k + 65537), at + k, f);
      return r;
    }
    for (Eigen::Index p = 0; p < post; ++p)
      for (Eigen::Index j = 1, left = 0; j < n; ++j, left -= pre) {
        if (left <= 0) pollInterrupt(), left = 65536;
        T* const to = r.data() + (j + p * n) * pre;
        for (Eigen::Index i = 0; i < pre; ++i) to[i] = f(to[i - pre], to[i]);
      }
    return r;
  }

  static rnd::Twister& rng() {
    static thread_local rnd::Twister g;
    return g;
  }
};

// g = gcd(a, b) = x * a + y * b for whole numbers a, b >= 0; T is double or uint64_t.
// Ref: Knuth, The Art of Computer Programming 2 (1997), 4.5.2, Algorithm X.
template <typename T>
struct Gcd {
  using Factor = std::conditional_t<std::is_floating_point<T>::value, double, int64_t>;
  T g;
  Factor x = 1, y = 0;
  Gcd(T a, T b) : g(a) {
    Factor x1 = 0, y1 = 1;
    while (b != 0) {
      T rest;
      if constexpr (std::is_floating_point<T>::value)
        rest = std::fmod(g, b);
      else
        rest = g % b;
      const Factor q = Factor((g - rest) / b);
      g = b;
      b = rest;
      // The factors of the last step, which is not used, can exceed the range.
      const Factor x2 = b != 0 ? x - q * x1 : 0, y2 = b != 0 ? y - q * y1 : 0;
      x = x1;
      y = y1;
      x1 = x2;
      y1 = y2;
    }
  }
};

template <typename Config>
void Lib<Config>::registerMath(In& in) {
  using B = typename In::Builtin;
  using M = MathHelpers<Config>;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  // ---- elementwise functions ----
  auto unary = [&](const char* name, auto f) {
    def(name, [name, f](In&, Values& a, int) {
      nargs(a, 1, 1);
      return one(M::map(a[0], name, f));
    });
  };
  unary("exp", [](auto x) { return std::exp(x); });
  unary("sin", [](auto x) { return std::sin(x); });
  unary("cos", [](auto x) { return std::cos(x); });
  unary("tan", [](auto x) { return std::tan(x); });
  unary("atan", [](auto x) { return std::atan(x); });
  unary("sinh", [](auto x) { return std::sinh(x); });
  unary("cosh", [](auto x) { return std::cosh(x); });
  unary("tanh", [](auto x) { return std::tanh(x); });
  unary("asinh", [](auto x) { return std::asinh(x); });
  unary("expm1", [](auto x) {
    using T = decltype(x);
    if constexpr (is_complex<T>::value) {
      const auto s = std::sin(x.imag() / 2);
      if (!(std::abs(x) < 1)) return std::exp(x) - T(1);
      return T(std::expm1(x.real()) * std::cos(x.imag()) - 2 * s * s, std::exp(x.real()) * std::sin(x.imag()));
    } else {
      return std::expm1(x);
    }
  });
  def("conj", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if constexpr (Config::integers)
      if (a[0].isComplexInteger()) {  // -(-128) saturates to 127 and a positive part of an unsigned class to 0
        const Array im = a[0].integerPart(true);
        return one(Array::complexInteger(a[0].integerPart(false), O::negate(im)));
      }
    return one(M::map(a[0], "conj", [](auto x) {
      using T = decltype(x);
      if constexpr (is_complex<T>::value)
        return std::conj(x);
      else
        return x;
    }));
  });
  // Functions whose real domain is limited return complex values outside of it.
  // A real array keeps the real function for its elements inside of the domain.
  auto domain = [&](const char* name, auto f, auto inside) {
    def(name, [name, f, inside](In&, Values& a, int) {
      nargs(a, 1, 1);
      const Array& x = a[0];
      std::vector<double> t;
      bool c = false;
      if (!x.isComplex() && isArithmeticClass(x.classId())) {
        const std::vector<double>& v = asVector<double>(x, t);
        c = !std::all_of(v.begin(), v.end(), inside);
      }
      if (!c) return one(M::map(x, name, f));
      if (!Config::complex) raise(std::string(name) + ": complex results are disabled in this build");
      const auto mixed = [f, inside](auto z) {
        using T = decltype(z);
        if constexpr (is_complex<T>::value)
          if (inside(double(z.real()))) return T(f(z.real()));
        return f(z);
      };
      return one(M::map(x, name, mixed, Config::complex));
    });
  };
  const auto nonnegative = [](double x) { return !(x < 0); };
  const auto withinOne = [](double x) { return !(std::abs(x) > 1); };
  domain(
      "sqrt",
      [](auto x) {
        using T = decltype(x);
        if constexpr (is_complex<T>::value) {
          using R = typename T::value_type;
          R re = x.real(), im = x.imag();
          if (re == 0 && im == 0) return T(0, im);
          R t = std::sqrt((std::abs(re) + std::abs(x)) / 2);
          if (re >= 0) return T(t, im / (2 * t));
          return T(std::abs(im) / (2 * t), std::copysign(t, im));
        } else {
          return std::sqrt(x);
        }
      },
      nonnegative);
  domain("log", [](auto x) { return std::log(x); }, nonnegative);
  domain("log10", [](auto x) { return std::log10(x); }, nonnegative);
  domain(
      "log2",
      [](auto x) {
        using T = decltype(x);
        if constexpr (is_complex<T>::value)
          return std::log(x) / std::log(typename T::value_type(2));
        else
          return std::log2(x);
      },
      nonnegative);
  domain(
      "log1p",
      [](auto x) {
        using T = decltype(x);
        if constexpr (is_complex<T>::value) {
          // The real part is small for small x, and log(1 + x) loses its digits.
          const auto a = x.real(), b = x.imag();
          if (!(std::abs(x) < 0.5)) return std::log(T(1) + x);
          return T(std::log1p(a * (2 + a) + b * b) / 2, std::atan2(b, 1 + a));
        } else {
          return std::log1p(x);
        }
      },
      [](double x) { return !(x < -1); });
  // On the cut above 1 the imaginary part has the sign that acos(x) = i * acosh(x) gives for real x.
  const auto aboveOne = [](auto f) {
    return [f](auto x) {
      using T = decltype(x);
      if constexpr (is_complex<T>::value)
        if (x.imag() == 0 && x.real() > 1) return std::conj(f(x));
      return f(x);
    };
  };
  domain("asin", aboveOne([](auto x) { return std::asin(x); }), withinOne);
  domain("acos", aboveOne([](auto x) { return std::acos(x); }), withinOne);
  domain("acosh", [](auto x) { return std::acosh(x); }, [](double x) { return !(x < 1); });
  domain("atanh", [](auto x) { return std::atanh(x); }, withinOne);

  // Functions that keep integer classes.
  auto rounding = [&](const char* name, auto f) {
    def(name, [name, f](In& in, Values& a, int) {
      const bool digits = std::strcmp(name, "round") == 0 && a.size() > 1;
      if (digits) return in.callLibrary("el_round", a, 1);
      nargs(a, 1, 1);
      const Array& x = a[0];
      if (isIntegerClass(x.classId())) return one(x);
      if (x.is(ClassId::Logical) || x.is(ClassId::Char)) return one(O::convert(x, ClassId::Double));
      return one(M::map(x, name, [f](auto v) {
        using T = decltype(v);
        if constexpr (is_complex<T>::value)
          return T(f(v.real()), f(v.imag()));
        else
          return T(f(v));
      }));
    });
  };
  rounding("floor", [](auto v) { return std::floor(v); });
  rounding("ceil", [](auto v) { return std::ceil(v); });
  rounding("round", [](auto v) { return std::round(v); });
  rounding("fix", [](auto v) { return std::trunc(v); });
  def("abs", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array& x = a[0];
    if (x.is(ClassId::UInt64)) return one(x);
    if (x.is(ClassId::Int64)) {
      std::vector<int64_t> r = x.convertedTo<int64_t>();
      for (int64_t& v : r) v = v < 0 ? Exact<int64_t>::sub(int64_t(0), v) : v;
      return one(Array::make(ClassId::Int64, x.dims(), std::move(r)));
    }
    if (isIntegerClass(x.classId()))
      return one(O::convert(M::map(x, "abs",
                                   [](auto v) {
                                     if constexpr (is_complex<decltype(v)>::value)
                                       return v;
                                     else
                                       return v < 0 ? -v : v;
                                   }),
                            x.classId()));
    if (x.isComplex()) return one(M::mapReal(x, "abs", [](auto v) { return std::abs(v); }));
    return one(M::map(x, "abs", [](auto v) {
      using T = decltype(v);
      if constexpr (is_complex<T>::value)
        return T(std::abs(v));
      else
        return std::abs(v);
    }));
  });
  def("sign", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array& x = a[0];
    Array r = M::map(x, "sign", [](auto v) {
      using T = decltype(v);
      if constexpr (is_complex<T>::value)
        return v == T(0) ? T(0) : v / std::abs(v);
      else
        return T(v > 0 ? 1 : v < 0 ? -1 : (std::isnan(v) ? v : 0));
    });
    return one(isIntegerClass(x.classId()) ? O::convert(r, x.classId()) : r);
  });
  def("real", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (!a[0].isComplex())
      return one(a[0].is(ClassId::Logical) || a[0].is(ClassId::Char) ? O::convert(a[0], ClassId::Double) : a[0]);
    if (a[0].isComplexInteger()) return one(a[0].integerPart(false));
    return one(M::mapReal(a[0], "real", [](auto v) { return std::real(v); }));
  });
  def("imag", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (!a[0].isComplex())
      return one(Array::zeros(isNumericClass(a[0].classId()) ? a[0].classId() : ClassId::Double, a[0].dims()));
    if (a[0].isComplexInteger()) return one(a[0].integerPart(true));
    return one(M::mapReal(a[0], "imag", [](auto v) { return std::imag(v); }));
  });
  def("angle", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    // std::arg of a real NaN is 0 or pi in some standard libraries.
    return one(M::mapReal(a[0], "angle", [](auto v) {
      if constexpr (std::is_floating_point<decltype(v)>::value) {
        return std::isnan(v) ? v : std::arg(v);
      } else {
        return std::arg(v);
      }
    }));
  });
  auto test = [&](const char* name, auto f) {
    def(name, [name, f](In&, Values& a, int) {
      nargs(a, 1, 1);
      const Array& x = a[0];
      if (!isArithmeticClass(x.classId())) raise(std::string(name) + ": input must be numeric, char or logical");
      std::vector<uint8_t> r(static_cast<size_t>(x.numel()));
      if (x.isComplex()) {
        std::vector<std::complex<double>> t;
        const auto& v = asVector<std::complex<double>>(x, t);
        for (size_t k = 0; k < v.size(); ++k) r[k] = f(v[k].real()) || f(v[k].imag());
      } else {
        std::vector<double> t;
        const auto& v = asVector<double>(x, t);
        eachPolled(v.size(), [f, to = r.data(), x = v.data()](size_t k) { to[k] = f(x[k]); });
      }
      return one(Array::make(ClassId::Logical, x.dims(), std::move(r)));
    });
  };
  test("isnan", [](double v) { return std::isnan(v); });
  test("isinf", [](double v) { return std::isinf(v); });
  def("isfinite", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array& x = a[0];
    std::vector<uint8_t> r(static_cast<size_t>(x.numel()));
    if (x.isComplex()) {
      std::vector<std::complex<double>> t;
      const auto& v = asVector<std::complex<double>>(x, t);
      for (size_t k = 0; k < v.size(); ++k) r[k] = std::isfinite(v[k].real()) && std::isfinite(v[k].imag());
    } else {
      std::vector<double> t;
      const auto& v = asVector<double>(x, t);
      for (size_t k = 0; k < v.size(); ++k) r[k] = std::isfinite(v[k]);
    }
    return one(Array::make(ClassId::Logical, x.dims(), std::move(r)));
  });
  unary("gamma", [](auto x) {
    using T = decltype(x);
    if constexpr (is_complex<T>::value) {
      raise("gamma: complex input is not supported");
      return x;
    } else {
      if (x < 0 && x == std::floor(x)) return T(std::numeric_limits<double>::infinity());  // the poles, and -Inf
      return std::tgamma(x);
    }
  });
  unary("gammaln", [](auto x) {
    using T = decltype(x);
    if constexpr (is_complex<T>::value) {
      raise("gammaln: complex input is not supported");
      return x;
    } else
      return T(special::logGammaReal(double(x)));
  });
  def("factorial", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(M::map(a[0], "factorial", [](auto x) {
      using T = decltype(x);
      if constexpr (is_complex<T>::value) {
        raise("factorial: input must be real");
        return x;
      } else {
        if (x < 0 || x != std::floor(x))
          raise("N must be an array of real non-negative integers", "Eigenkleid:factorial:NNegativeInt");
        return T(std::round(std::tgamma(double(x) + 1)));
      }
    }));
  });

  // ---- elementwise binary functions ----
  auto binaryOp = [&](const char* name, syntax::Op op) {
    def(name, [op](In&, Values& a, int) {
      const bool many = op == syntax::Op::Add || op == syntax::Op::EMul || op == syntax::Op::Mul;
      nargs(a, 2, many ? size_t(-1) : 2);
      Array r = O::binary(op, a[0], a[1]);
      for (size_t k = 2; k < a.size(); ++k) r = O::binary(op, r, a[k]);
      return one(r);
    });
  };
  binaryOp("plus", syntax::Op::Add);
  binaryOp("minus", syntax::Op::Sub);
  binaryOp("times", syntax::Op::EMul);
  binaryOp("mtimes", syntax::Op::Mul);
  binaryOp("rdivide", syntax::Op::EDiv);
  binaryOp("ldivide", syntax::Op::ELDiv);
  binaryOp("mrdivide", syntax::Op::Div);
  binaryOp("mldivide", syntax::Op::LDiv);
  binaryOp("power", syntax::Op::EPow);
  binaryOp("mpower", syntax::Op::Pow);
  binaryOp("eq", syntax::Op::Eq);
  binaryOp("ne", syntax::Op::Ne);
  binaryOp("lt", syntax::Op::Lt);
  binaryOp("le", syntax::Op::Le);
  binaryOp("gt", syntax::Op::Gt);
  binaryOp("ge", syntax::Op::Ge);
  binaryOp("and", syntax::Op::And);
  binaryOp("or", syntax::Op::Or);
  def("not", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(O::logicalNot(a[0]));
  });
  def("uminus", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(O::negate(a[0]));
  });
  def("uplus", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(a[0]);
  });
  def("xor", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    Array x = O::convert(a[0], ClassId::Logical), y = O::convert(a[1], ClassId::Logical);
    return one(O::compare(syntax::Op::Ne, x, y));
  });
  // Real binary functions computed in double and converted back to an integer class when one is involved.
  auto realBinary = [&](const char* name, auto f, bool floatOnly = false) {
    def(name, [name, f, floatOnly](In&, Values& a, int) {
      nargs(a, 2, 2);
      if (a[0].isComplex() || a[1].isComplex()) raise(std::string(name) + ": complex input is not supported");
      if (floatOnly && (isIntegerClass(a[0].classId()) || isIntegerClass(a[1].classId())))
        raise(std::string("Invalid data type. Inputs to ") + name + " must be single or double",
              "Eigenkleid:" + std::string(name) + ":inputType");
      ClassId rc = O::arithClass(a[0], a[1], name);
      std::vector<double> ta, tb;
      const auto& A = asVector<double>(a[0], ta);
      const auto& B = asVector<double>(a[1], tb);
      Dims d;
      std::vector<double> r = broadcast<double>(A, a[0].dims(), B, a[1].dims(), d, name, f);
      Array out = Array::make(ClassId::Double, d, std::move(r));
      return one(rc == ClassId::Double ? out : O::convert(out, rc));
    });
  };
  // An operand of another class is first converted to the integer class of the result.
  auto remainder = [&](const char* name, bool isMod, auto f) {
    // The remainder is 0 when x / y is an integer apart from rounding.
    const auto exact = [f](double unit) {
      return [f, unit](double x, double y) {
        if (y != std::floor(y)) {
          const double q = x / y, n = std::round(q);
          if (std::isfinite(q) && std::abs(q - n) <= unit * std::abs(n)) return std::copysign(0.0, x);
        }
        return f(x, y);
      };
    };
    realBinary(name, exact(double(std::numeric_limits<float>::epsilon())));
    const B single = *in.findBuiltin(name);
    realBinary(name, exact(std::numeric_limits<double>::epsilon()));
    const B number = *in.findBuiltin(name);
    def(name, [single, number](In& in, Values& a, int nargout) {
      const bool low = a.size() == 2 && (a[0].is(ClassId::Single) || a[1].is(ClassId::Single));
      return (low ? single : number)(in, a, nargout);
    });
    if constexpr (Config::integers) {
      const B plain = *in.findBuiltin(name);
      def(name, [name, isMod, plain](In& in, Values& a, int nargout) {
        if (a.size() != 2 || !(isIntegerClass(a[0].classId()) || isIntegerClass(a[1].classId())))
          return plain(in, a, nargout);
        const ClassId rc = O::arithClass(a[0], a[1], name);
        for (Array& x : a)
          if (!x.is(rc)) x = O::convert(x, rc);
        if (!is64BitClass(rc)) return plain(in, a, nargout);
        // One loop for each function is faster than a test for each element.
        const auto run = [&](auto f) { return one(O::int64Op(rc, a[0], a[1], name, f)); };
        if (isMod)
          return run([](auto r, auto x, auto y) {
            using R = decltype(r);
            return Exact<R>::mod(castScalar<R>(x), castScalar<R>(y));
          });
        return run([](auto r, auto x, auto y) {
          using R = decltype(r);
          return Exact<R>::rem(castScalar<R>(x), castScalar<R>(y));
        });
      });
    }
  };
  remainder("mod", true, [](double x, double y) {
    if (y == 0) return x;
    if (std::isinf(y))
      return std::isinf(x) ? std::numeric_limits<double>::quiet_NaN() : (x == 0 || (x > 0) == (y > 0) ? x : y);
    double r = std::fmod(x, y);
    if (r != 0 && ((r < 0) != (y < 0))) r += y;
    // A zero has the sign of y, but mod(x, x) is x - x.
    return r != 0 ? r : x == y ? 0.0 : std::copysign(0.0, y);
  });
  remainder("rem", false,
            [](double x, double y) { return x == y && x != 0 && std::isfinite(x) ? 0.0 : std::fmod(x, y); });
  // idivide(a, b, rounding): integer division; 'fix' rounds toward zero.
  if constexpr (Config::integers)
    def("idivide", [](In&, Values& a, int) {
      nargs(a, 2, 3);
      const std::string how = a.size() > 2 ? lower(text(a[2], "Rounding")) : "fix";
      if (how != "fix" && how != "round" && how != "ceil" && how != "floor")
        raise("idivide: the rounding must be 'fix', 'round', 'ceil' or 'floor'", "Eigenkleid:idivide:badRounding");
      const char mode = how == "floor" ? 'd' : how[0];
      const ClassId rc = O::arithClass(a[0], a[1], "idivide");
      if (!isIntegerClass(rc)) raise("idivide: at least one input must be an integer", "Eigenkleid:idivide:badInput");
      const auto real = [mode](double x, double y) {
        const double q = x / y;
        return mode == 'f' ? std::trunc(q) : mode == 'r' ? std::round(q) : mode == 'c' ? std::ceil(q) : std::floor(q);
      };
      if (!is64BitClass(rc)) return one(O::intOp(rc, a[0], a[1], "idivide", real));
      return one(O::int64Op(rc, a[0], a[1], "idivide", [mode, real](auto r, auto x, auto y) {
        using R = decltype(r);
        const auto whole = [](auto v) { return double(castScalar<R>(v)) == double(v); };
        if (whole(x) && whole(y)) return Exact<R>::idivide(castScalar<R>(x), castScalar<R>(y), mode);
        return roundSaturate<R>(real(double(x), double(y)));
      }));
    });
  realBinary("atan2", [](double y, double x) { return std::atan2(y, x); }, true);
  realBinary("hypot", [](double x, double y) { return std::hypot(x, y); }, true);
  // [g, x, y, ...] = gcd(a, b, ...) with g = a .* x + b .* y + ...
  def("gcd", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 2, size_t(-1));
    if (std::any_of(a.begin(), a.end(), [](const Array& v) { return v.isComplex(); }))
      return in.callLibrary("el_gaussgcd", a, nargout);
    if (size_t(std::max(nargout, 1)) > a.size() + 1) raise("Too many output arguments", "Eigenkleid:TooManyOutputs");
    for (const Array& v : a) {
      if (!isArithmeticClass(v.classId()) || v.is(ClassId::Char) || v.isComplex())
        raise("gcd: the inputs must be real numbers", "Eigenkleid:gcd:badInput");
      if (isIntegerClass(v.classId())) continue;
      std::vector<double> t;
      for (double x : asVector<double>(v, t))
        if (std::isinf(x) || x != std::floor(x))
          raise("gcd: the inputs must be whole numbers", "Eigenkleid:gcd:notInteger");
    }
    // One pair; part 0 is the divisor, and parts 1 and 2 are the factors.
    const auto pair = [](const Array& u, const Array& v, int part) {
      const ClassId rc = O::arithClass(u, v, "gcd");
      const auto run = [&](auto tag) {
        using T = decltype(tag);
        using M = std::conditional_t<std::is_same<T, double>::value, double, uint64_t>;
        std::vector<T> tu, tv;
        const auto magnitude = [](T x) { return x > T(0) ? M(x) : M(M(0) - M(x)); };
        Dims d;
        std::vector<T> r =
            broadcast<T>(asVector<T>(u, tu), u.dims(), asVector<T>(v, tv), v.dims(), d, "gcd", [&](T x, T y) {
              const Gcd<M> g(magnitude(x), magnitude(y));
              if (part == 0) return castScalar<T>(g.g);
              const auto f = part == 1 ? g.x : g.y;
              return castScalar<T>((part == 1 ? x : y) < T(0) ? -f : f);
            });
        return Array::make(std::is_same<T, double>::value ? ClassId::Double : rc, d, std::move(r));
      };
      if (rc == ClassId::Int64) return run(int64_t());
      if (rc == ClassId::UInt64) return run(uint64_t());
      const Array r = run(double());
      return rc == ClassId::Double ? r : O::convert(r, rc);
    };
    Array g = a[0];
    Values factors;
    for (size_t k = 1; k < a.size(); ++k) {
      if (nargout > 1) {
        const Array x = pair(g, a[k], 1);
        if (k == 1) {
          factors.push_back(x);
        } else {
          for (Array& f : factors) f = O::binary(syntax::Op::EMul, f, x);
        }
        factors.push_back(pair(g, a[k], 2));
      }
      g = pair(g, a[k], 0);
    }
    factors.insert(factors.begin(), g);
    return factors;
  });
  def("nthroot", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    if (a[0].isComplex() || !isArithmeticClass(a[0].classId()))
      raise("X must be a real numeric array", "Eigenkleid:nthroot:ComplexX");
    if (a[1].isComplex() || !isArithmeticClass(a[1].classId()))
      raise("N must be a real numeric array", "Eigenkleid:nthroot:ComplexN");
    for (double n : a[1].convertedTo<double>())
      if (n == 0 || std::isnan(n)) raise("N must be a nonzero real value", "Eigenkleid:nthroot:InvalidN");
    std::vector<double> A = a[0].convertedTo<double>(), N = a[1].convertedTo<double>();
    Dims d;
    std::vector<double> r = broadcast<double>(A, a[0].dims(), N, a[1].dims(), d, "nthroot", [](double x, double n) {
      if (x < 0 && std::fmod(n, 2) != 1 && std::fmod(n, 2) != -1)
        raise("If X is negative, N must be an odd integer", "Eigenkleid:nthroot:NegXNotOddIntegerN");
      const double r = std::pow(std::abs(x), 1.0 / n);
      return std::signbit(x) && std::abs(std::fmod(n, 2)) == 1 ? -r : r;
    });
    return one(Array::make(ClassId::Double, d, std::move(r)));
  });

  // ---- random numbers ----
  auto random = [&](const char* name, int kind) {
    def(name, [kind](In&, Values& a, int) {
      // Legacy seeding: rand('state' | 'seed' | 'twister', s) seeds the shared generator; rand('state') returns its
      // state as uint32 words.
      if (a.size() == 1 && isText(a[0])) {
        std::string g = lower(a[0].text());
        if (g == "state" || g == "seed" || g == "twister") {
          std::vector<uint32_t> words = M::rng().state();
          Eigen::Index nw = Eigen::Index(words.size());
          return one(Array::make(ClassId::UInt32, {nw, 1}, std::move(words)));
        }
      }
      if (a.size() == 2 && isText(a[0])) {
        std::string g = lower(a[0].text());
        if (g == "state" || g == "seed" || g == "twister") {
          if (!isArithmeticClass(a[1].classId()) || a[1].isComplex() || a[1].isEmpty())
            raise("The seed must be a real numeric value", "Eigenkleid:rand:badSeed");
          std::vector<double> v = a[1].convertedTo<double>();
          if (M::rng().restore(v)) return Values{};
          if (v.size() == 1 && v[0] >= 0 && v[0] == std::floor(v[0]) && v[0] < 4294967296.0) {
            M::rng().seed(uint32_t(v[0]));
          } else {
            std::vector<uint32_t> words;
            for (double x : v) {
              uint64_t bits;
              std::memcpy(&bits, &x, sizeof bits);
              words.push_back(uint32_t(bits));
              words.push_back(uint32_t(bits >> 32));
            }
            std::seed_seq seq(words.begin(), words.end());
            M::rng().seed(seq);
          }
          return Values{};
        }
      }
      ClassId c = ClassId::Double;
      bool cplx;
      Dims d = sizeArgs(a, 0, c, cplx);
      auto& g = M::rng();
      if (kind == 0 && c == ClassId::Single) {
        Array r = Array::zeros(c, d);
        for (float& e : r.mutableData<float>()) e = rnd::uniformSingle(g);
        return one(r);
      }
      Array r = Array::zeros(ClassId::Double, d);
      auto& v = r.mutableData<double>();
      rnd::Normal normal;
      double* const out = v.data();
      if (kind == 0)
        eachPolled(v.size(), [&g, out](size_t k) { out[k] = rnd::uniform(g); });
      else
        eachPolled(v.size(), [&g, &normal, out](size_t k) { out[k] = normal(g); });
      return one(c == ClassId::Double ? r : O::convert(r, c));
    });
  };
  random("rand", 0);
  random("randn", 1);
  def("randi", [](In&, Values& a, int) {
    nargs(a, 1, size_t(-1));
    double lo = 1, hi;
    const Array& r0 = a[0];
    if (!isArithmeticClass(r0.classId()) || r0.isComplex() || (r0.numel() != 1 && r0.numel() != 2))
      raise("The first input must be a positive integer IMAX, or a 2-element vector [IMIN IMAX]",
            "Eigenkleid:randi:invalidLimits");
    if (r0.numel() == 2) {
      lo = r0.elementAs<double>(0);
      hi = r0.elementAs<double>(1);
    } else {
      hi = r0.elementAs<double>(0);
    }
    if (lo != std::floor(lo) || hi != std::floor(hi) || !std::isfinite(lo) || !std::isfinite(hi))
      raise("IMIN and IMAX must be integer values", "Eigenkleid:randi:invalidLimits");
    if (hi < lo) raise("IMAX must be greater than or equal to IMIN", "Eigenkleid:randi:invalidLimits");
    if (hi - lo + 1 > 9007199254740991.0)
      raise("The range of random integers must be less than flintmax", "Eigenkleid:randi:invalidLimits");
    ClassId c = ClassId::Double;
    bool cplx;
    Dims d = sizeArgs(a, 1, c, cplx);
    Array r = Array::zeros(ClassId::Double, d);
    for (double& e : r.mutableData<double>()) e = double(rnd::integer(int64_t(lo), int64_t(hi), M::rng()));
    return one(c == ClassId::Double ? r : O::convert(r, c));
  });
  def("randperm", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    Eigen::Index n = count(a[0]), k = a.size() > 1 ? count(a[1]) : n;
    checkSize({1, n});
    std::vector<double> v(static_cast<size_t>(n));
    std::iota(v.begin(), v.end(), pos(0));
    rnd::shuffle(v, M::rng());
    v.resize(size_t(std::min(k, n)));
    Eigen::Index m = Eigen::Index(v.size());
    return one(Array::make(ClassId::Double, {1, m}, std::move(v)));
  });
  def("rng", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 0, 2);
    // As the generator itself, one for each worker.
    static thread_local std::string type = "twister";
    static thread_local double seed = 0;
    auto settings = [] {
      Array s = Array::structArray({1, 1}, {"Type", "Seed", "State"});
      StructData& d = s.mutableStruct();
      d.values[0] = Array::charRow(type);
      d.values[1] = Array::make(ClassId::UInt32, {1, 1}, std::vector<uint32_t>{uint32_t(seed)});
      std::vector<uint32_t> state = M::rng().state();
      d.values[2] = Array::make(ClassId::UInt32, {Eigen::Index(state.size()), 1}, std::move(state));
      return s;
    };
    Values prev{settings()};
    if (a.empty()) return prev;
    auto generator = [](const Array& g) {
      static const char* names[] = {"twister",  "simdtwister", "combrecursive", "multfibonacci", "philox",
                                    "threefry", "v4",          "v5uniform",     "v5normal"};
      if (!isText(g)) raise("The generator must be a character vector or a string scalar", "Eigenkleid:rng:badType");
      std::string n = lower(g.text());
      for (const char* k : names)
        if (n == k) return n == "simdtwister" ? std::string("simdTwister") : g.text();
      raise("Unknown random number generator '" + g.text() + "'", "Eigenkleid:rng:badType");
    };
    auto seedOf = [](const Array& s) {
      if (!isArithmeticClass(s.classId()) || s.isComplex() || s.numel() != 1)
        raise("The seed must be a nonnegative integer scalar less than 2^32", "Eigenkleid:rng:badSeed");
      double v = s.elementAs<double>(0);
      if (!(v >= 0) || v != std::floor(v) || v >= 4294967296.0)
        raise("The seed must be a nonnegative integer scalar less than 2^32", "Eigenkleid:rng:badSeed");
      return v;
    };
    std::string newType = type;
    double newSeed = seed;
    auto newGenerator = M::rng();
    bool restored = false;
    const Array& x = a[0];
    if (x.is(ClassId::Struct)) {
      if (a.size() > 1) raise("A settings structure cannot be combined with a generator", "Eigenkleid:rng:badSettings");
      const StructData& d = x.structData();
      if (x.numel() != 1 || d.fields.size() != 3 || d.find("Type") < 0 || d.find("Seed") < 0 || d.find("State") < 0)
        raise("The settings must be a scalar structure with the fields Type, Seed and State",
              "Eigenkleid:rng:badSettings");
      newType = generator(d.values[size_t(d.find("Type"))]);
      newSeed = seedOf(d.values[size_t(d.find("Seed"))]);
      // Settings with an empty state start at the seed.
      const Array& state = d.values[size_t(d.find("State"))];
      if (!state.isEmpty()) {
        restored = isArithmeticClass(state.classId()) && !state.isComplex() &&
                   newGenerator.restore(state.convertedTo<double>());
        if (!restored) raise("The field State is not a state of the generator", "Eigenkleid:rng:badSettings");
      }
    } else if (isText(x)) {
      std::string s = lower(x.text());
      if (s == "default") {
        if (a.size() > 1) raise("'default' cannot be combined with a generator", "Eigenkleid:rng:badSettings");
        newType = "twister";
        newSeed = 0;
      } else if (s == "shuffle") {
        if (a.size() > 1) newType = generator(a[1]);
        newSeed = double(uint32_t(std::chrono::system_clock::now().time_since_epoch().count()));
      } else {
        raise("Unknown option '" + x.text() + "'", "Eigenkleid:rng:badOption");
      }
    } else {
      newSeed = seedOf(x);
      if (a.size() > 1) newType = generator(a[1]);
    }
    type = newType;
    seed = newSeed;
    if (restored)
      M::rng() = newGenerator;
    else
      M::rng().seed(uint32_t(seed));
    if (nargout > 0) return prev;
    return {};
  });
  // x * 2^fix(e), and the fraction and exponent of x, without overflow of an intermediate value.
  def("el_ldexp", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    Dims d;
    std::vector<double> r = broadcast<double>(a[0].convertedTo<double>(), a[0].dims(), a[1].convertedTo<double>(),
                                              a[1].dims(), d, "pow2", [](double x, double e) {
                                                if (std::isnan(e)) return e;
                                                return std::ldexp(x, int(std::clamp(e, -5000.0, 5000.0)));
                                              });
    return one(Array::make(ClassId::Double, d, std::move(r)));
  });
  def("el_frexp", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 1);
    std::vector<double> f = a[0].convertedTo<double>(), e(f.size(), 0.0);
    for (size_t k = 0; k < f.size(); ++k) {
      int n = 0;
      if (std::isfinite(f[k])) f[k] = std::frexp(f[k], &n);
      e[k] = n;
    }
    return {Array::make(ClassId::Double, a[0].dims(), std::move(f)),
            Array::make(ClassId::Double, a[0].dims(), std::move(e))};
  });
  if (const B* log2 = in.findBuiltin("log2")) {
    const B plain = *log2;
    def("log2", [plain](In& in, Values& a, int nargout) {
      return nargout > 1 ? in.callLibrary("el_log2", a, nargout) : plain(in, a, nargout);
    });
  }
}

}  // namespace internal
}  // namespace Eigenkleid

#endif
