// Eigenkleid: builtins for special functions: Bessel, Airy, gamma, beta, error, integral and elliptic functions,
// primes.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibrarySpecial_H
#define Eigenkleid_LibrarySpecial_H

#include "ComplexSpecial.h"

namespace Eigenkleid {
namespace internal {

// ---- functions written in the language ----
static constexpr const char scriptSpecial[] = R"EL(
function y = acotd(x), y = atand(1 ./ el_float(x)); end
function y = acscd(x), y = asind(1 ./ el_float(x)); end
function y = asecd(x), y = acosd(1 ./ el_float(x)); end
function y = cotd(x), [s, c] = el_sincosd(el_float(x)); y = c ./ s; y(s == 0) = Inf; end
function y = secd(x), [~, c] = el_sincosd(el_float(x)); y = 1 ./ c; end
function y = cscd(x), s = el_sincosd(el_float(x)); y = 1 ./ s; end
function x = el_float(x)
  el_check(isnumeric(x) || islogical(x) || ischar(x), 'trigonometry', 'the input must be numeric');
  if ~isfloat(x), x = double(x); end
end
function y = realsqrt(x)
  if isinteger(x), error('Eigenkleid:realsqrt:InvalidInput', 'realsqrt: the input must be floating point'); end
  if ~isreal(x) || any(x(:) < 0), error('Eigenkleid:realsqrt:ComplexResult', 'realsqrt: the result is complex'); end
  y = sqrt(el_float(x)); end
function y = reallog(x)
  if ~isreal(x) || any(x(:) < 0), error('Eigenkleid:reallog:complexResult', 'reallog: the result is complex'); end
  y = log(el_float(x)); end
function z = realpow(x, y)
  z = x .^ y;
  if ~isreal(z), error('Eigenkleid:realpow:complexResult', 'realpow: the result is complex'); end
end
% Conjugate pairs first, by ascending real part with the negative imaginary part first, then the real numbers.
function y = cplxpair(x, tol, dim)
  el_check(isnumeric(x), 'cplxpair', 'the input must be numeric');
  if nargin < 2 || isempty(tol), if isa(x, 'single'), tol = 100 * eps('single'); else, tol = 100 * eps; end, end
  el_check(isnumeric(tol) && isscalar(tol) && isreal(tol) && tol >= 0 && tol < 1, 'cplxpair', 'the tolerance must be a scalar from 0 to 1');
  if nargin < 3, dim = find(size(x) ~= 1, 1); if isempty(dim), dim = 1; end, end
  el_check(isnumeric(dim) && isscalar(dim) && dim >= 1 && dim == fix(dim) && dim <= ndims(x), 'cplxpair', 'invalid dimension');
  y = x; if isempty(x), return; end
  order = [dim, 1:dim-1, dim+1:ndims(x)]; p = permute(x, order); s = size(p); p = reshape(p, s(1), []);
  for k = 1:size(p, 2), p(:, k) = el_cplxpair(p(:, k), tol); end
  y = ipermute(reshape(p, s), order);
end
function y = el_cplxpair(x, tol)
  r = abs(imag(x)) <= tol * abs(x); y = [zeros(sum(~r), 1, 'like', x); sort(real(x(r)))];
  lo = x(~r & imag(x) < 0); hi = x(~r & imag(x) > 0); n = numel(lo);
  if numel(hi) ~= n, error('Eigenkleid:cplxpair:noPair', 'cplxpair: could not pair all complex numbers'); end
  if n == 0, return; end
  [~, o] = sortrows([real(lo) imag(lo)]); lo = lo(o); [~, o] = sortrows([real(hi) -imag(hi)]); hi = hi(o);
  used = false(n, 1); first = 1;
  for k = 1:n
    % The candidates are sorted, so the search ends where the real part is too large.
    while first <= n && used(first), first = first + 1; end
    best = 0; d = tol * abs(lo(k));
    for j = first:n
      if real(hi(j)) > real(lo(k)) + d, break; end
      e = abs(hi(j) - conj(lo(k))); if ~used(j) && e <= d && (best == 0 || e < bestd), best = j; bestd = e; if e == 0, break; end, end
    end
    if best == 0, error('Eigenkleid:cplxpair:noPair', 'cplxpair: could not pair all complex numbers'); end
    used(best) = true; y(2*k-1) = conj(hi(best)); y(2*k) = hi(best);
  end
end
)EL";

template <typename Config>
struct SpecialFns {
  using L = Lib<Config>;
  using O = Ops<Config>;
  using Values = std::vector<Array>;
  using Cx = std::complex<double>;

  [[noreturn]] static void fail(const char* name, const char* reason, const char* message) {
    raise(std::string(name) + ": " + message, std::string("Eigenkleid:") + name + ":" + reason);
  }
  static void requireNumeric(const Array& a, const char* name) {
    if (!isArithmeticClass(a.classId()) || a.is(ClassId::Char) || a.is(ClassId::Logical))
      fail(name, "inputType", "the inputs must be numeric");
  }
  static void requireFloat(const Array& a, const char* name) {
    if (!isFloatClass(a.classId())) fail(name, "inputType", "the inputs must be single or double");
  }
  static void requireReal(const Array& a, const char* name) {
    if (a.isComplex()) fail(name, "complexInput", "the inputs must be real");
  }
  static ClassId resultClass(const Values& a, size_t n) {
    for (size_t k = 0; k < n; ++k)
      if (a[k].is(ClassId::Single)) return ClassId::Single;
    return ClassId::Double;
  }
  template <typename T>
  static Array result(ClassId c, const Dims& d, std::vector<T>&& v) {
    Array r = Array::make(ClassId::Double, d, std::move(v), is_complex<T>::value);
    r.narrowComplex();
    if constexpr (Config::integers)
      if (c == ClassId::Single) r = O::convert(r, ClassId::Single);
    return r;
  }
  // The common dimensions of the first n inputs, where scalars expand.
  static Dims commonDims(const Values& a, size_t n, const char* name) {
    size_t at = 0;
    for (size_t k = 1; k < n; ++k)
      if (a[at].numel() == 1) at = k;
    for (size_t k = 0; k < n; ++k)
      if (a[k].numel() != 1 && a[k].dims() != a[at].dims())
        fail(name, "sizeMismatch", "the inputs must have the same size or be scalars");
    return a[at].dims();
  }
  // Elementwise function of up to three real inputs.
  template <typename F>
  static Array map(const Values& a, size_t n, const char* name, F f) {
    const Dims d = commonDims(a, n, name);
    std::vector<double> v[3];
    for (size_t k = 0; k < n; ++k) v[k] = a[k].template convertedTo<double>();
    using R = decltype(f(static_cast<const double*>(nullptr)));
    std::vector<R> r(static_cast<size_t>(numelOf(d)));
    eachPolled(r.size(), [&](size_t i) {
      double x[3] = {0, 0, 0};
      for (size_t k = 0; k < n; ++k) x[k] = v[k][v[k].size() == 1 ? 0 : i];
      r[i] = f(x);
    });
    return result(resultClass(a, n), d, std::move(r));
  }
  static bool upperTail(const Values& a, size_t at, const char* name) {
    if (a.size() <= at) return false;
    const std::string s = L::isText(a[at]) ? L::lower(a[at].text()) : "";
    if (s != "lower" && s != "upper") fail(name, "badTail", "the tail must be 'lower' or 'upper'");
    return s == "upper";
  }
  static void requireUnitInterval(const Array& a, const char* name) {
    for (double x : a.convertedTo<double>())
      if (x < 0 || x > 1) fail(name, "outOfRange", "the first input must be from 0 to 1");
  }
  static void requirePositive(const Array& a, const char* name, bool orZero = false) {
    for (double x : a.convertedTo<double>())
      if (x < 0 || (x == 0 && !orZero))
        fail(name, "outOfRange", orZero ? "the parameter must not be negative" : "the parameters must be positive");
  }

  // Order and argument of a Bessel function: equal sizes, a scalar, or a row of orders and a column of arguments.
  static Values besselCall(const char* name, bessel::Kind kind, const Array& nu, const Array& z, bool scaled,
                           int nargout) {
    if (!isArithmeticClass(nu.classId()) || nu.is(ClassId::Char) || !isArithmeticClass(z.classId()) ||
        z.is(ClassId::Char))
      fail(name, "inputType", "the inputs must be numeric");
    if (nu.isComplex()) fail(name, "complexOrder", "the order must be real");
    const std::vector<double> n = nu.template convertedTo<double>();
    const std::vector<Cx> x = z.template convertedTo<Cx>();
    const bool grid =
        nu.ndims() == 2 && z.ndims() == 2 && nu.rows() == 1 && nu.numel() > 1 && z.numel() > 1 && z.rows() == z.numel();
    const Dims d = grid ? Dims{z.numel(), nu.numel()} : commonDims({nu, z}, 2, name);
    std::vector<Cx> r(static_cast<size_t>(numelOf(d)));
    std::vector<double> error(r.size());
    eachPolled(r.size(), [&](size_t k) {
      const size_t i = n.size() == 1 ? 0 : grid ? k / x.size() : k, j = x.size() == 1 ? 0 : grid ? k % x.size() : k;
      const bessel::Result v = bessel::evaluate(kind, n[i], x[j], scaled);
      r[k] = v.value;
      error[k] = v.error;
    });
    Values out{result(resultClass({nu, z}, 2), d, std::move(r))};
    if (nargout > 1) out.push_back(Array::make(ClassId::Double, d, std::move(error)));
    return out;
  }
  static bool scaleOption(const Values& a, size_t at, const char* name) {
    if (a.size() <= at) return false;
    if (!isArithmeticClass(a[at].classId()) || a[at].is(ClassId::Char) || a[at].numel() != 1)
      fail(name, "badOption", "the scale option must be 0 or 1");
    return a[at].template elementAs<double>(0) != 0;
  }
  // Elementwise function of one complex input.
  template <typename F>
  static Array mapComplex(const Array& a, F f) {
    std::vector<Cx> v = a.convertedTo<Cx>();
    eachPolled(v.size(), [&](size_t k) { v[k] = f(v[k]); });
    return result(a.is(ClassId::Single) ? ClassId::Single : ClassId::Double, a.dims(), std::move(v));
  }

  template <typename T>
  static Array sparseOf(const Array& a) {
    const Eigen::Map<const Mat<T>> m(a.data<T>().data(), a.rows(), a.numel() / std::max<Eigen::Index>(a.rows(), 1));
    return Array::sparse(ClassId::Double, SparseStorage<T>(m.sparseView()));
  }

  // ---- integers ----

  static uint64_t maxInteger(ClassId c) {  // integers above it are not all represented
    return c == ClassId::Single ? uint64_t(1) << 24 : c == ClassId::Double ? uint64_t(1) << 53 : ~uint64_t(0);
  }
  static Array integers(const std::vector<uint64_t>& v, ClassId c) {
    const Dims d{1, Eigen::Index(v.size())};
    if (!isIntegerClass(c) && c != ClassId::Single) c = ClassId::Double;
    Array r = Array::zeros(c, d);
    r.visitArithmetic([&](auto tag) {
      using T = decltype(tag);
      if constexpr (!is_complex<T>::value) {
        auto& data = r.template mutableData<T>();
        for (size_t k = 0; k < v.size(); ++k) data[k] = T(v[k]);
      }
      return 0;
    });
    return r;
  }
  static bool isPrimeValue(double x) {
    if (std::isnan(x) || (std::isfinite(x) && x != std::floor(x)))
      fail("isprime", "notInteger", "the input must contain only integers");
    x = std::abs(x);
    return x < 9007199254740992.0 && special::isPrime(uint64_t(x));  // larger numbers are even
  }
  // A Gaussian integer.
  static bool isPrimeValue(const Cx& z) {
    const double a = std::abs(z.real()), b = std::abs(z.imag());
    if (a == 0 || b == 0) return isPrimeValue(a + b) && std::fmod(a + b, 4) == 3;
    if (a != std::floor(a) || b != std::floor(b)) fail("isprime", "notInteger", "the input must contain only integers");
    if (a > 2147483648.0 || b > 2147483648.0) fail("isprime", "tooLarge", "the complex input is too large");
    return special::isPrime(uint64_t(a) * uint64_t(a) + uint64_t(b) * uint64_t(b));
  }
};

template <typename Config>
void Lib<Config>::registerSpecial(In& in) {
  using S = SpecialFns<Config>;
  using special::Tail;
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f)); };

  // ---- one real input ----
  auto real1 = [&](const char* name, double (*f)(double)) {
    def(name, [name, f](In&, Values& a, int) {
      nargs(a, 1, 1);
      if (!isArithmeticClass(a[0].classId()) || a[0].is(ClassId::Char))
        S::fail(name, "inputType", "the input must be numeric");
      S::requireReal(a[0], name);
      return one(S::map(a, 1, name, [f](const double* x) { return f(x[0]); }));
    });
  };
  // The same functions for complex arguments; real arguments go to the functions that were there before.
  auto complex1 = [&](const char* name, special::Cx (*f)(const special::Cx&)) {
    if constexpr (Config::complex) {
      const typename In::Builtin real = *in.findBuiltin(name);
      def(name, [name, real, f](In& in, Values& a, int nargout) {
        if (a.size() != 1 || !a[0].isComplex()) return real(in, a, nargout);
        S::requireFloat(a[0], name);
        return one(S::mapComplex(a[0], [f](const special::Cx& z) { return f(z); }));
      });
    }
  };
  real1("erfcx", special::erfcx);
  real1("erfinv", special::erfInverse);
  real1("erfcinv", special::erfcInverse);
  real1("erfi", special::erfi);
  real1("dawson", special::dawson);
  complex1("erf", special::erf);
  complex1("erfc", special::erfc);
  complex1("erfcx", special::erfcx);
  complex1("erfi", special::erfi);
  complex1("dawson", special::dawson);
  complex1("gamma", special::gamma);
  complex1("gammaln", special::logGamma);
  real1("sinpi", [](double x) {
    double s, c;
    bessel::sinCosPi(x, s, c);
    return s;
  });
  real1("cospi", [](double x) {
    double s, c;
    bessel::sinCosPi(x, s, c);
    return c;
  });

  // ---- gamma and beta functions ----
  def("gammaincinv", [](In&, Values& a, int) {
    nargs(a, 2, 3);
    for (size_t k = 0; k < 2; ++k) {
      S::requireNumeric(a[k], "gammaincinv");
      S::requireReal(a[k], "gammaincinv");
    }
    S::commonDims(a, 2, "gammaincinv");
    S::requireUnitInterval(a[0], "gammaincinv");
    S::requirePositive(a[1], "gammaincinv", true);
    const bool upper = S::upperTail(a, 2, "gammaincinv");
    return one(
        S::map(a, 2, "gammaincinv", [upper](const double* x) { return special::gammaIncInverse(x[0], x[1], upper); }));
  });
  for (bool inverse : {false, true}) {
    const char* name = inverse ? "betaincinv" : "betainc";
    def(name, [name, inverse](In&, Values& a, int) {
      nargs(a, 3, 4);
      for (size_t k = 0; k < 3; ++k) {
        if (inverse)
          S::requireFloat(a[k], name);
        else
          S::requireNumeric(a[k], name);
        S::requireReal(a[k], name);
      }
      S::commonDims(a, 3, name);
      S::requireUnitInterval(a[0], name);
      S::requirePositive(a[1], name);
      S::requirePositive(a[2], name);
      const bool upper = S::upperTail(a, 3, name);
      return one(S::map(a, 3, name, [=](const double* x) {
        return inverse ? special::betaIncInverse(x[0], x[1], x[2], upper) : special::betaInc(x[0], x[1], x[2], upper);
      }));
    });
  }
  def("beta", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    for (const Array& x : a) {
      S::requireNumeric(x, "beta");
      S::requireReal(x, "beta");
    }
    return one(S::map(a, 2, "beta", [](const double* x) { return special::beta(x[0], x[1]); }));
  });

  // ---- integers ----
  def("isprime", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array& x = a[0];
    if (!isArithmeticClass(x.classId())) S::fail("isprime", "inputType", "the input must be numeric");
    std::vector<uint8_t> r(static_cast<size_t>(x.numel()));
    x.visitArithmetic([&](auto tag) {
      using T = decltype(tag);
      const auto& v = x.template data<T>();
      eachPolled(r.size(), [&](size_t k) {
        if constexpr (is_complex<T>::value)
          r[k] = S::isPrimeValue(typename S::Cx(v[k]));
        else if constexpr (std::is_same_v<T, uint64_t>)
          r[k] = special::isPrime(v[k]);
        else if constexpr (std::is_same_v<T, int64_t>)
          r[k] = special::isPrime(v[k] < 0 ? uint64_t(0) - uint64_t(v[k]) : uint64_t(v[k]));
        else
          r[k] = S::isPrimeValue(double(v[k]));
      });
      return 0;
    });
    return one(Array::make(ClassId::Logical, x.dims(), std::move(r)));
  });
  def("factor", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 1);
    const Array& q = a[0];
    if (!isArithmeticClass(q.classId()) || q.isComplex() || q.numel() != 1)
      S::fail("factor", "inputType", "the input must be a real nonnegative integer");
    const double x = q.template elementAs<double>(0);
    if (!(x >= 0) || x != std::floor(x)) S::fail("factor", "inputType", "the input must be a real nonnegative integer");
    if (!isIntegerClass(q.classId()) && x > double(S::maxInteger(q.classId())))
      S::fail("factor", "tooLarge", "the input is too large for its class");
    const std::vector<uint64_t> f = special::factorize(q.template elementAs<uint64_t>(0));
    if (nargout < 2) return one(S::integers(f, q.classId()));
    std::vector<uint64_t> p;
    std::vector<double> n;
    for (uint64_t v : f) {
      if (p.empty() || p.back() != v) {
        p.push_back(v);
        n.push_back(0);
      }
      ++n.back();
    }
    const Dims d{1, Eigen::Index(n.size())};
    return Values{S::integers(p, q.classId()), Array::make(ClassId::Double, d, std::move(n))};
  });
  def("primes", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array& q = a[0];
    if (!isArithmeticClass(q.classId()) || q.isComplex() || q.numel() != 1)
      S::fail("primes", "inputType", "the input must be a real scalar");
    const double x = q.template elementAs<double>(0);
    if (std::isnan(x) || x == bessel::kInf) S::fail("primes", "notFinite", "the input must be finite");
    if (x > 1e10) S::fail("primes", "tooLarge", "the input is too large");
    if (x >= 17) checkSize({1, Eigen::Index(x / std::log(x))});  // there are more primes than x / log(x)
    return one(S::integers(special::primesUpTo(x < 2 ? 0 : uint64_t(x)), q.classId()));
  });

  if constexpr (Config::complex) {
    using Cx = std::complex<double>;
    using bessel::Kind;

    // ---- Bessel functions ----
    static constexpr std::pair<const char*, Kind> names[] = {
        {"besselj", Kind::J}, {"bessely", Kind::Y}, {"besseli", Kind::I}, {"besselk", Kind::K}};
    for (const auto& p : names) {
      const char* name = p.first;
      const Kind kind = p.second;
      def(name, [name, kind](In&, Values& a, int nargout) {
        nargs(a, 2, 3);
        return S::besselCall(name, kind, a[0], a[1], S::scaleOption(a, 2, name), nargout);
      });
    }
    def("besselh", [](In&, Values& a, int nargout) {
      nargs(a, 2, 4);
      double k = 1;
      if (a.size() > 2) {
        k = a[1].numel() == 1 && isArithmeticClass(a[1].classId()) ? a[1].template elementAs<double>(0) : 0;
        if (k != 1 && k != 2) S::fail("besselh", "badKind", "the kind must be 1 or 2");
      }
      return S::besselCall("besselh", k == 1 ? Kind::H1 : Kind::H2, a[0], a[a.size() > 2 ? 2 : 1],
                           S::scaleOption(a, 3, "besselh"), nargout);
    });
    def("airy", [](In&, Values& a, int nargout) {
      nargs(a, 1, 3);
      const Array& z = a[a.size() > 1 ? 1 : 0];
      S::requireNumeric(z, "airy");
      double k = 0;
      if (a.size() > 1) {
        k = isArithmeticClass(a[0].classId()) && !a[0].is(ClassId::Char) && a[0].numel() == 1
                ? a[0].template elementAs<double>(0)
                : -1;
        if (k != 0 && k != 1 && k != 2 && k != 3) S::fail("airy", "badKind", "the kind must be 0, 1, 2 or 3");
      }
      const bool scaled = S::scaleOption(a, 2, "airy");
      std::vector<double> error;
      Values out{S::mapComplex(z, [&](const Cx& x) {
        const bessel::Result r = bessel::airy(int(k), x, scaled);
        error.push_back(r.error);
        return r.value;
      })};
      if (nargout > 1) out.push_back(Array::make(ClassId::Double, z.dims(), std::move(error)));
      return out;
    });

    // ---- integrals ----
    auto complex1 = [&](const char* name, special::Cx (*f)(const special::Cx&)) {
      in.addFunction(
          name,
          [name, f](In&, Values& a, int) {
            nargs(a, 1, 1);
            S::requireNumeric(a[0], name);
            Array r = S::mapComplex(a[0].isSparse() ? a[0].full() : a[0], f);
            if constexpr (Config::sparse)
              if (a[0].isSparse())
                return one(r.isComplex() ? S::template sparseOf<Cx>(r) : S::template sparseOf<double>(r));
            return one(r);
          },
          true);
    };
    complex1("expint", special::expint);
    complex1("cosint", special::cosint);
    complex1("sinint", special::sinint);

    // The regularized incomplete gamma function; its values are complex for negative x.
    def("gammainc", [](In&, Values& a, int) {
      nargs(a, 2, 3);
      for (size_t k = 0; k < 2; ++k) {
        if (!isArithmeticClass(a[k].classId()) || a[k].is(ClassId::Char))
          S::fail("gammainc", "inputType", "the inputs must be numeric");
        S::requireReal(a[k], "gammainc");
      }
      S::commonDims(a, 2, "gammainc");
      S::requirePositive(a[1], "gammainc", true);
      Tail tail = Tail::Lower;
      if (a.size() > 2) {
        const std::string s = isText(a[2]) ? lower(a[2].text()) : "";
        if (s == "upper")
          tail = Tail::Upper;
        else if (s == "scaledlower")
          tail = Tail::ScaledLower;
        else if (s == "scaledupper")
          tail = Tail::ScaledUpper;
        else if (s != "lower")
          S::fail("gammainc", "badTail", "the tail must be 'lower', 'upper', 'scaledlower' or 'scaledupper'");
      }
      return one(S::map(a, 2, "gammainc", [tail](const double* x) { return special::gammaInc(x[0], x[1], tail); }));
    });
    // log(beta) with implicit expansion; the logarithm of a negative value is complex.
    def("betaln", [](In&, Values& a, int) {
      nargs(a, 2, 2);
      for (const Array& x : a) {
        S::requireNumeric(x, "betaln");
        S::requireReal(x, "betaln");
      }
      Dims d;
      std::vector<Cx> r =
          broadcast<Cx>(a[0].template convertedTo<double>(), a[0].dims(), a[1].template convertedTo<double>(),
                        a[1].dims(), d, "betaln", [](double x, double y) {
                          bool negative;
                          const double v = special::logBeta(x, y, negative);
                          return Cx(v, negative ? bessel::kPi : 0.0);
                        });
      return one(S::result(S::resultClass(a, 2), d, std::move(r)));
    });
    // psi(z), or the derivative of order k with psi(k, z).
    def("psi", [](In&, Values& a, int) {
      nargs(a, 1, 2);
      const Array& z = a.back();
      S::requireFloat(z, "psi");
      double k = 0;
      if (a.size() > 1) {
        S::requireNumeric(a[0], "psi");
        k = a[0].numel() == 1 && !a[0].isComplex() ? a[0].template elementAs<double>(0) : -1;
        if (!(k >= 0) || k != std::floor(k)) S::fail("psi", "badOrder", "the order must be a nonnegative integer");
      }
      const Values v{z};
      if (k == 0) {
        if (z.isComplex()) return one(S::mapComplex(z, [](const Cx& x) { return special::psi(x); }));
        return one(S::map(v, 1, "psi", [](const double* x) { return special::psi(x[0]); }));
      }
      S::requireReal(z, "psi");
      S::requirePositive(z, "psi", true);
      return one(S::map(v, 1, "psi", [k](const double* x) { return special::polygamma(k, x[0]); }));
    });
    // [sn, cn, dn, error] = ellipj(u, m): equal sizes, a scalar, or a column u and a row m.
    def("ellipj", [](In&, Values& a, int nargout) {
      nargs(a, 2, 3);
      for (size_t k = 0; k < 2; ++k) S::requireNumeric(a[k], "ellipj");
      if (a[1].isComplex()) S::fail("ellipj", "complexInput", "the parameter must be real");
      const Array &u = a[0], &m = a[1];
      const bool grid =
          u.ndims() == 2 && m.ndims() == 2 && u.numel() > 1 && u.rows() == u.numel() && m.rows() == 1 && m.numel() > 1;
      const Dims d = grid ? Dims{u.numel(), m.numel()} : S::commonDims(a, 2, "ellipj");
      const std::vector<Cx> x = u.template convertedTo<Cx>();
      const std::vector<double> p = m.template convertedTo<double>();
      const size_t n = size_t(numelOf(d));
      std::vector<Cx> r[3];
      for (auto& v : r) v.resize(n);
      for (size_t k = 0; k < n; ++k) {
        const size_t i = x.size() == 1 ? 0 : grid ? k % x.size() : k, j = p.size() == 1 ? 0 : grid ? k / x.size() : k;
        const special::Elliptic e = special::ellipj(x[i], p[j]);
        r[0][k] = e.sn;
        r[1][k] = e.cn;
        r[2][k] = e.dn;
      }
      Values out;
      for (auto& v : r) out.push_back(S::result(S::resultClass(a, 2), d, std::move(v)));
      if (nargout > 3) out.push_back(Array::zeros(ClassId::Double, d));
      return out;
    });
  }
  // The scripts use subscripts from 1 and most value classes, as those in LibraryScript.h.
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse)
    in.addScriptFunctions(scriptSpecial);
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibrarySpecial_H
