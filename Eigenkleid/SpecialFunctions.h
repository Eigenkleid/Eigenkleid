// Eigenkleid: scalar special functions: gamma and beta families, error functions, exponential integrals, elliptic
// functions, and prime numbers.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_SpecialFunctions_H
#define Eigenkleid_SpecialFunctions_H

#include <array>
#include <cstdint>

#include "Bessel.h"
#include "EventSignal.h"

namespace Eigenkleid {
namespace internal {
namespace special {

using bessel::Cx;
using bessel::kEps;
using bessel::kInf;
using bessel::kNaN;
using bessel::kPi;

static constexpr double kEuler = 0.57721566490153286061;

// ---- elementary parts ----

// log(1 + x) - x without cancellation.
inline double log1pmx(double x) {
  if (!(x > -0.6 && x < 1.5)) return std::log1p(x) - x;
  const double r = x / (2 + x), t = r * r;
  double s = 0, p = t;
  for (int k = 3; k < 200; k += 2) {
    const double d = p / k;
    s += d;
    if (d <= 0.1 * kEps * s) break;
    p *= t;
  }
  return r * (2 * s - x);
}

// The same from x and 1 + x, where 1 + x is known better than x near -1.
inline double log1pmx(double x, double onePlusX) { return x < -0.6 ? std::log(onePlusX) - x : log1pmx(x); }

// Coefficients of the series of log Gamma(x) - ((x - 1/2) log x - x + log(2 pi) / 2). Ref: DLMF 5.11.1.
static constexpr double kStirling[] = {1.0 / 12,          -1.0 / 360, 1.0 / 1260,         -1.0 / 1680,       1.0 / 1188,
                                       -691.0 / 360360.0, 1.0 / 156,  -3617.0 / 122400.0, 43867.0 / 244188.0};
inline double stirling(double x) {  // for x >= 10
  const double t = 1 / (x * x);
  double s = 0;
  for (int k = int(std::size(kStirling)) - 1; k >= 0; --k) s = s * t + kStirling[k];
  return s / x;
}

// log Gamma(c + a) - log Gamma(c) for a >= 0 and c > 0 with a small relative error, also for small a.
inline double logGammaRatio(double a, double c) {
  double shift = 0;
  if (c < 1e-300 && a > 1e-10) shift = std::log(a) - std::log(c++);
  for (; c < 10; ++c) shift += std::log1p(a / c);
  const double l = std::log1p(a / c), t = 1 / (c * c);
  double corr = 0, p = 1 / c;
  for (size_t k = 0; k < std::size(kStirling); ++k, p *= t)
    corr += kStirling[k] * p * std::expm1(-(2 * double(k) + 1) * l);
  return a * std::log(c) + c * log1pmx(a / c) + (a - 0.5) * l + corr - shift;
}

// Positive nodes on [-1, 1] and half weights of the Gauss-Legendre rule with 20 points. Ref: DLMF 3.5(v).
static constexpr double kGaussNode[] = {0.076526521133497333755, 0.22778585114164507808, 0.37370608871541956067,
                                        0.510867001950827098,    0.63605368072651502545, 0.74633190646015079261,
                                        0.83911697182221882339,  0.91223442825132590587, 0.96397192727791379127,
                                        0.99312859918509492479};
static constexpr double kGaussWeight[] = {0.076376693565362925349, 0.074586493236301873394, 0.071048054659191025665,
                                          0.065844319224588313449, 0.059097265980759208656, 0.050965059908620217518,
                                          0.041638370788352374362, 0.031336024167054531785, 0.020300714900193470666,
                                          0.0088070035695760591559};

// The integral of exp(g(s)) over 0 <= s < end, where g(0) = 0 and g is concave and decreases to -inf, with a slope and
// a curvature at 0 of about -slope and -curvature.
template <typename G>
double tailIntegral(double slope, double curvature, double end, G g) {
  // The point where slope * s + curvature * s^2 / 2 = 40, moved until g is below -38.
  slope = std::max(slope, 0.0);
  double last = 80 / (slope + std::sqrt(slope * slope + 80 * curvature));
  for (int k = 0; k < 60 && last < end && g(last) > -38; ++k) last *= 1.25;
  last = std::min(last, end);
  static constexpr int panels = 6;
  const double h = last / panels;
  double sum = 0;
  for (size_t k = 0; k < std::size(kGaussNode); ++k) {
    double part = 0;
    for (int i = panels - 1; i >= 0; --i)
      part += std::exp(g(h * (i + 0.5 + 0.5 * kGaussNode[k]))) + std::exp(g(h * (i + 0.5 - 0.5 * kGaussNode[k])));
    sum += kGaussWeight[k] * part;
  }
  return sum * h;
}

// ---- incomplete gamma function ----

// The factor x^a exp(-x) / Gamma(a + 1). For large a only second-order terms and the Stirling series remain.
inline double gammaFactor(double a, double x) {
  if (x == 0) return a == 0 ? 1 : 0;
  if (a >= 10) return std::exp(a * log1pmx((x - a) / a, x / a) - stirling(a)) / std::sqrt(2 * kPi * a);
  const double h = std::exp(-x / 2);
  return h * std::pow(x, a) / std::tgamma(a + 1) * h;
}

struct Tails {
  double lower, upper;    // P and Q
  double ratioP, ratioQ;  // the same divided by the factor above
};

inline double gammaSeries(double a, double x) {  // Ref: DLMF 8.7.1
  double s = 1, t = 1;
  for (int n = 1; n < 100000; ++n) {
    t *= x / (a + n);
    s += t;
    if (std::abs(t) <= 0.25 * kEps * std::abs(s)) break;
  }
  return s;
}
inline double gammaFraction(double a, double x) {  // Ref: DLMF 8.9.2
  double b = x + 1 - a, c = kInf, d = 1 / b, h = d;
  for (int i = 1; i < 100000; ++i) {
    const double an = -i * (i - a);
    b += 2;
    d = 1 / (an * d + b);
    c = b + an / c;
    const double e = c * d;
    h *= e;
    if (std::abs(e - 1) <= 0.5 * kEps) break;
  }
  return a * h;
}

// P(a, x) and Q(a, x) for a >= 0 and x >= 0. For large a near x the integral itself is evaluated; for small a the
// complement comes from its logarithm. Ref: DLMF 8.2(i), 8.7, 8.9.
inline Tails gammaTails(double a, double x) {
  if (std::isnan(a) || std::isnan(x) || (std::isinf(a) && std::isinf(x))) return {kNaN, kNaN, kNaN, kNaN};
  if (a == 0) return {1, 0, std::exp(x), 0};
  if (x == 0 || std::isinf(a)) return {0, 1, 1, kInf};
  if (std::isinf(x)) return {1, 0, kInf, 0};
  // For x >= 1 the difference is accurate, and it agrees exactly with the same expression in the language.
  if (a == 1) return {-std::expm1(-x), std::exp(-x), (x < 1 ? std::expm1(x) : std::exp(x) - 1) / x, 1 / x};
  const double f = gammaFactor(a, x);
  if (a >= 100 && x > 0.5 * a && x < 2 * a) {
    // Near the maximum of the integrand both integrals are computed, farther away the smaller tail only.
    const bool both = std::abs(x - a) < std::sqrt(a);
    double p = 0, q = 0;
    if (both || x <= a)
      p = a * tailIntegral(a - 1 - x, a - 1, 1.0,
                           [=](double s) { return s < 1 ? (x + 1 - a) * s + (a - 1) * log1pmx(-s) : -kInf; });
    if (both || x > a)
      q = a * tailIntegral(x - a + 1, a - 1, kInf, [=](double s) { return (a - 1 - x) * s + (a - 1) * log1pmx(s); });
    if (both) return {f * p, f * q, p, q};
    return x <= a ? Tails{f * p, 1 - f * p, p, (1 - f * p) / f} : Tails{1 - f * q, f * q, (1 - f * q) / f, q};
  }
  if (a < 1 && x < 1.5) {
    double s = 0, t = 1;
    for (int n = 1; n < 100; ++n) {
      t *= -x / n;
      const double d = t / (a + n);
      s += d;
      if (std::abs(d) <= 0.1 * kEps * std::abs(s)) break;
    }
    const double l = a * std::log(x) - logGammaRatio(a, 1) + std::log1p(a * s), p = std::exp(l), q = -std::expm1(l);
    return {p, q, p / f, q / f};
  }
  if (a <= 40 && a == std::floor(a) && x >= 0.5 * a && x < 700) {  // a finite sum. Ref: DLMF 8.4.10.
    double s = 1, t = 1;
    for (double k = 1; k < a; ++k) s += t *= x / k;
    const double q = s * std::exp(-x);
    return {x < a + 1 ? f * gammaSeries(a, x) : 1 - q, q, x < a + 1 ? gammaSeries(a, x) : (1 - q) / f, s * a / (t * x)};
  }
  if (x < a + 1) {
    const double r = gammaSeries(a, x);
    return {f * r, 1 - f * r, r, (1 - f * r) / f};
  }
  const double r = gammaFraction(a, x);
  return {1 - f * r, f * r, (1 - f * r) / f, r};
}

// P(a, -x) / factor(a, -x) for x > 0: exp(-x) M(a, a + 1, x), a sum of positive terms. Ref: DLMF 8.5.1.
inline double gammaNegativeRatio(double a, double x) {
  if (std::isnan(a) || std::isnan(x)) return kNaN;
  if (a == 0) return std::exp(-x);
  if (a == 1) return -std::expm1(-x) / x;
  if (x > 1e8) {  // the mean over the Poisson distribution, to second order
    const double q = 1 / (1 + a / x) / x;
    return a * q * (1 + q * q * x);
  }
  const double mode = std::floor(x);
  double s = 0;
  double t = gammaFactor(mode, x);
  for (double n = mode, u = t; n >= 0; --n) {
    s += u * a / (a + n);
    if (u <= 0.01 * kEps * t) break;
    u *= n / x;
  }
  for (double n = mode + 1, u = t * x / n; u > 0.01 * kEps * t; u *= x / ++n) s += u * a / (a + n);
  return s;
}

enum class Tail { Lower, Upper, ScaledLower, ScaledUpper };

inline Cx gammaInc(double x, double a, Tail tail) {
  if (x < 0) {
    if (std::isinf(x)) return kNaN;
    if (a == 1 && tail == Tail::Lower) return -std::expm1(-x);
    if (a == 1 && tail == Tail::Upper) return std::exp(-x);
    if (a == 1 && tail == Tail::ScaledUpper) return 1 / x;
    const double r = gammaNegativeRatio(a, -x);
    if (tail == Tail::ScaledLower) return r;
    // factor(a, -x) without its phase exp(i pi a)
    const double h = std::exp(-x / 2);
    const double f = a >= 10
                         ? std::exp(a * log1pmx((-x - a) / a) - stirling(a)) / std::sqrt(2 * kPi * a) * h * h * h * h
                         : h * std::pow(-x, a) / std::tgamma(a + 1) * h;
    const Cx phase = bessel::cisPi(a), p = a == 0 ? Cx(1.0) : phase * (f * r);
    if (tail == Tail::Lower) return p;
    if (tail == Tail::Upper) return 1.0 - p;
    return a == 0 ? Cx(0.0) : std::conj(phase) / f - r;
  }
  const Tails t = gammaTails(a, x);
  return tail == Tail::Lower         ? t.lower
         : tail == Tail::Upper       ? t.upper
         : tail == Tail::ScaledLower ? t.ratioP
                                     : t.ratioQ;
}

// The root w in (lo, hi) of a function f that is concave in log w, from f and its derivative in log w. A step that
// leaves the bracket becomes a bisection step.
template <typename F>
double solveLog(double w, double lo, double hi, bool increasing, F f) {
  double previous = kInf;
  for (int it = 0; it < 300; ++it) {
    double v, d;
    f(w, v, d);
    if (v == 0) break;
    if ((v < 0) == increasing)
      lo = w;
    else
      hi = w;
    double next = w * std::exp(-v / d);
    if (!(next > lo && next < hi) || !std::isfinite(v)) {
      const double a = std::max(lo, 5e-324), b = std::min(hi, 1e308);
      next = std::sqrt(a) * std::sqrt(b);
      if (b <= a * 1.5) next = a + (b - a) / 2;
      if (next == w || next == lo || next == hi) break;
      previous = kInf;
      w = next;
      continue;
    }
    const double step = std::abs(next - w);
    if (step <= 4 * kEps * w && step >= previous) break;
    w = next;
    if (step <= 0.25 * kEps * w) break;
    previous = step;
  }
  return w;
}

// The inverse of P (or Q) in x, by Newton's method on the logarithm of the smaller tail.
inline double gammaIncInverse(double y, double a, bool upper) {
  if (std::isnan(y) || std::isnan(a) || std::isinf(a)) return kNaN;
  if (a == 0) return 0;  // the limit; the lower function is 1 for all x > 0
  if (y == 0) return upper ? kInf : 0;
  if (y == 1) return upper ? 0 : kInf;
  const bool useUpper = (y <= 0.5) == upper;
  const double t = y <= 0.5 ? y : 1 - y;  // exact
  if (a == 1) return useUpper ? -std::log(t) : -std::log1p(-t);
  const double lower = useUpper ? 1 - t : t;
  // The first term of the series is a lower bound of the root.
  double x = std::exp((std::log(lower) + (a < 20 ? std::lgamma(a + 1)
                                                 : (a + 0.5) * std::log(a) - a + 0.918938533204672742 + stirling(a))) /
                      a);
  if (a < 20) {
    const double direct = std::pow(lower * std::tgamma(a + 1), 1 / a);
    if (!useUpper && direct < 0.1 * kEps) return direct;
    if (direct == 0) return 0;
  }
  if (a > 10) x = a;
  if (x == 0) return 0;
  return solveLog(x, 0, kInf, !useUpper, [&](double w, double& v, double& d) {
    const Tails g = gammaTails(a, w);
    const double p = useUpper ? g.upper : g.lower, r = useUpper ? g.ratioQ : g.ratioP;
    v = p > 0.5 * t && p < 2 * t ? std::log1p((p - t) / t) : std::log(p / t);
    d = (useUpper ? -a : a) / r;
  });
}

// ---- beta function ----

// Gamma(a + b) / (Gamma(a + 1) Gamma(b + 1)) for a, b >= 0, as a logarithm.
inline double logBetaFactor(double a, double b) {
  if (a > b) std::swap(a, b);
  if (a >= 10) {
    const double r = a / b;  // log(a + b) = log(b) + log1p(r)
    return -(a + 0.5) * std::log(r) + (a + b - 0.5) * std::log1p(r) - 1.5 * std::log(b) - 0.918938533204672742 +
           stirling(a + b) - stirling(a) - stirling(b);
  }
  if (b >= 10) return logGammaRatio(a, b) - std::log(b) - logGammaRatio(a, 1);
  return std::log(std::tgamma(1 + a + b) / (std::tgamma(1 + a) * std::tgamma(1 + b))) - std::log(a + b);
}
// 1 / (a B(a, b)) as a logarithm; its relative error stays small when it is near 0.
inline double logInverseBeta(double a, double b) {
  if (a <= 1) return logGammaRatio(a, b) - logGammaRatio(a, 1);
  return logBetaFactor(a, b) + std::log(b);
}

template <typename T>
T psi(T z);

inline double beta(double a, double b) {
  if (std::isnan(a) || std::isnan(b) || std::isinf(a) || std::isinf(b)) return kNaN;
  if (a == 0 || b == 0) return (a == 0 ? b : a) <= 0 && std::floor(a + b) == a + b && a + b != 0 ? kNaN : kInf;
  // Recurrence to positive arguments. Ref: DLMF 5.12.1, 5.5.1.
  double f = 1;
  if ((a < 0 && a == std::floor(a)) || (b < 0 && b == std::floor(b))) return kNaN;
  if (std::min(a, b) < -1000) {
    auto sign = [](double x) { return x > 0 || std::fmod(std::floor(x), 2) == 0 ? 1.0 : -1.0; };
    const double c = a + b;
    if (c <= 0 && c == std::floor(c)) return 0;
    return sign(a) * sign(b) * sign(c) * std::exp(std::lgamma(a) + std::lgamma(b) - std::lgamma(c));
  }
  for (; a < 0; ++a) f *= (a + b) / a;
  for (; b < 0; ++b) f *= (a + b) / b;
  if (f == 0) return 0;
  if (a + b < 170) {
    // Gamma of the rounded sum s = a + b - e, corrected by the factor 1 - e psi(s) of 1 / Gamma. The rounding errors of
    // the sum, the product and the quotient are known exactly. Ref: Dekker, Numer. Math. 18 (1971) 224.
    // https://doi.org/10.1007/BF01397083
    const double big = std::max(a, b), small = std::min(a, b), s = big + small, e = small - (s - big);
    if (small == 1) return f / big;
    if (big < 1) return f * (1 / a + 1 / b) * (std::tgamma(1 + a) * std::tgamma(1 + b) / std::tgamma(1 + a + b));
    if (small < 1e-200) return f / small;
    const double x = std::tgamma(big), y = std::tgamma(small), z = std::tgamma(s), c = -e * psi(s);
    const double product = x * y, quotient = product / z;
    if (std::isinf(product)) return f * (x / z * y) * (1 + c);
    const double rest = std::fma(-quotient, z, product) + std::fma(x, y, -product);
    return f * (quotient + (rest / z + quotient * c));
  }
  return f * std::exp(-logBetaFactor(a, b)) / a / b;
}
// log |B(a, b)| and its sign.
inline double logBeta(double a, double b, bool& negative) {
  negative = false;
  if (std::isnan(a) || std::isnan(b) || std::isinf(a) || std::isinf(b)) return kNaN;
  if (a > 0 && b > 0) {
    if (std::max(a, b) < 10 && std::min(a, b) > 1e-200) return std::log(beta(a, b));
    if (std::min(a, b) >= 10) return -logBetaFactor(a, b) - std::log(a) - std::log(b);
    if (a > b) std::swap(a, b);
    return b >= 10 ? logGammaRatio(a, 1) - std::log(a) - logGammaRatio(a, b)
                   : -logBetaFactor(a, b) - std::log(a) - std::log(b);
  }
  const double v = beta(a, b);
  negative = v < 0;
  if (v != 0 && std::isfinite(v)) return std::log(std::abs(v));
  return std::lgamma(a) + std::lgamma(b) - std::lgamma(a + b);
}

// ---- incomplete beta function ----

// A point of (0, 1) with its distance from 1; the smaller of the two numbers is exact.
struct Unit {
  double x, y;
  static Unit fromX(double x) { return {x, 1 - x}; }
  Unit swapped() const { return {y, x}; }
  // x b - y a with a small relative error.
  double balance(double a, double b) const {
    const double p = x * b, q = y * a;
    const double rest = x > y ? ((1 - x) - y) * b : -((1 - y) - x) * a;  // from the rounding of the larger number
    return (p - q) + ((std::fma(x, b, -p) - std::fma(y, a, -q)) + rest);
  }
  double logX() const { return x > 0.5 ? std::log1p(-y) : std::log(x); }
  double logY() const { return y > 0.5 ? std::log1p(-x) : std::log(y); }
};

// a / (a + b) without overflow.
inline double betaMean(double a, double b) { return a > b ? 1 / (1 + b / a) : a / b / (1 + a / b); }

// log of x^a y^b / (a B(a, b)).
inline double logBetaPower(double a, double b, const Unit& u) {
  if (std::min(a, b) >= 10) {
    // The sum of the first-order terms is zero, so only second-order terms remain.
    const double delta = u.balance(a, b);
    return a * log1pmx(delta / a, u.x * (1 + b / a)) + b * log1pmx(-delta / b, u.y * (1 + a / b)) + stirling(a + b) -
           stirling(a) - stirling(b) + 0.5 * (-std::log(a) - std::log1p(a / b) - 1.83787706640934548);
  }
  return a * u.logX() + b * u.logY() + logInverseBeta(a, b);
}

struct BetaTails {
  double lower, upper;  // I_x(a, b) and its complement
  double logLower;      // log I_x(a, b)
  double power;         // x^a y^b / (a B(a, b)) / I_x(a, b); a times this is the slope of logLower in log x, times y
};

inline double betaSeries(double a, double b, double x) {  // Ref: DLMF 8.17.8
  double s = 1, t = 1;
  for (int n = 0; n < 100000; ++n) {
    t *= (a + b + n) / (a + 1 + n) * x;
    s += t;
    if (t <= 0.25 * kEps * s) break;
  }
  return s;
}
// I_x(a, b) divided by x^a y^b / (a B(a, b)). Its terms have no cancellation for x below the mean.
// Ref: Didonato & Morris, ACM Trans. Math. Softw. 18 (1992) 360.
// https://doi.org/10.1145/131766.131776
inline double betaFraction(double a, double b, const Unit& u) {
  const double lambda = -u.balance(a, b);
  auto denominator = [&](double n) {
    return n + (n == 0 ? 0 : n * (b - n) * u.x / (a + 2 * n - 1)) +
           (a + n) / (a + 2 * n + 1) * (lambda + 1 + n * (1 + u.y));
  };
  double d = 1 / denominator(0), c = kInf, h = d;
  for (int n = 1; n < 100000; ++n) {
    const double q = a + 2 * n - 1;
    const double t = (a + n - 1) / q * ((a + b + n - 1) / q) * n * (b - n) * u.x * u.x, w = denominator(n);
    d = 1 / (t * d + w);
    c = w + t / c;
    const double e = c * d;
    h *= e;
    if (std::abs(e - 1) <= 0.5 * kEps) break;
  }
  return a * h;
}

// Both tails. The tail on the near side of the mean is computed and the other is its complement; for small
// parameters the complement comes from the logarithm. Ref: DLMF 8.17. Didonato & Morris (1992).
inline BetaTails betaTails(double a, double b, const Unit& u, bool swappedBefore = false) {
  auto swapped = [&] {
    const BetaTails t = betaTails(b, a, u.swapped(), true);
    const double l = t.lower > 0.5 ? std::log(t.upper) : std::log1p(-t.lower);
    return BetaTails{t.upper, t.lower, l, std::exp(logBetaPower(a, b, u) - l)};
  };
  if (a <= 1 && u.x <= 0.7 && b * u.x <= 1) {
    double s = 0, t = 1;
    for (int n = 1; n < 1000; ++n) {
      t *= (n - b) / n * u.x;
      const double d = t / (a + n);
      s += d;
      if (std::abs(d) <= 0.1 * kEps * std::abs(s) || t == 0) break;
    }
    const double head = a * u.logX() + logInverseBeta(a, b), l = head + std::log1p(a * s);
    // The direct product has a smaller error than exp(l) where the logarithm is large.
    const double p = std::max(a, b) < 10 && l < -1
                         ? std::pow(u.x, a) * (1 + a * s) * (b / (a + b)) *
                               (std::tgamma(1 + a + b) / (std::tgamma(1 + a) * std::tgamma(1 + b)))
                         : std::exp(l);
    return {p, -std::expm1(l), l, std::exp(b * u.logY()) / (1 + a * s)};
  }
  if (!swappedBefore && b <= 1 && u.y <= 0.7 && a * u.y <= 1) return swapped();
  const double mean = betaMean(a, b);
  if (!swappedBefore && u.x > mean) return swapped();
  double r;
  if (std::min(a, b) >= 100 && u.x > 0.3 * mean) {
    // The integral from 0 to x with t = x (1 - s).
    const double ratio = u.x / u.y;
    const double slope = -u.balance(a - 1, b - 1) / u.y, curvature = (a - 1) + (b - 1) * ratio * ratio;
    r = a / u.y * tailIntegral(slope, curvature, 1.0, [&](double s) {
          return s < 1 ? -slope * s + (a - 1) * log1pmx(-s) + (b - 1) * log1pmx(s * ratio) : -kInf;
        });
  } else if (u.x <= 0.5 && (a + b) * u.x <= a + 1) {
    r = betaSeries(a, b, u.x);
  } else {
    r = betaFraction(a, b, u);
  }
  if (!std::isfinite(r)) r = 1;  // overflow of the largest parameters, where the tail is 0
  const double l = logBetaPower(a, b, u) + std::log(r), p = std::exp(l);
  return {p, 1 - p, l, 1 / r};
}

inline double betaInc(double x, double a, double b, bool upper) {
  if (std::isnan(x) || std::isnan(a) || std::isnan(b) || (std::isinf(a) && std::isinf(b))) return kNaN;
  if (x == 0 || x == 1) return (x == 1) != upper;
  if (std::isinf(a)) return upper;
  if (std::isinf(b)) return !upper;
  const BetaTails t = betaTails(a, b, Unit::fromX(x));
  return upper ? t.upper : t.lower;
}

// The point x with I_x(a, b) = p for 0 < p <= 1/2, by Newton's method on log I in log x or log(1 - x).
inline Unit betaRoot(double p, double a, double b) {
  if (a == b && p == 0.5) return {0.5, 0.5};
  if (b < 1e-250 && p < 1e-100 && a > 1e-100) {  // I is proportional to b here; avoid subnormal numbers
    b = std::scalbn(b, 600);
    p = std::scalbn(p, 600);
  }
  const double logP = std::log(p), logC = logInverseBeta(a, b);
  // The first term of the power series.
  double first = std::exp((logP - logC) / a);
  if (first * (b + 1) < 0.1 * kEps) {
    const double direct =
        std::max(a, b) < 100 && std::min(a, b) > 1e-200 && p > 1e-300 ? std::pow(p * a * beta(a, b), 1 / a) : first;
    return Unit::fromX(a == 1 && b == 1 ? p : direct);
  }
  auto step = [&](const Unit& u, double& v, double& slope) {
    const BetaTails t = betaTails(a, b, u);
    v = t.lower > 0.5 * p && t.lower < 2 * p && p > 1e-290 ? std::log1p((t.lower - p) / p) : t.logLower - logP;
    slope = a * t.power;
  };
  double v, d;
  step({0.5, 0.5}, v, d);
  if (v == 0) return {0.5, 0.5};
  const double mean = betaMean(a, b), other = betaMean(b, a);
  if (v > 0) {
    double x = std::min(first, 0.5);
    if (std::min(a, b) > 10) x = std::min(mean, 0.5);
    x = solveLog(x, 0, 0.5, true, [&](double w, double& f, double& g) {
      const Unit u = Unit::fromX(w);
      step(u, f, g);
      g /= u.y;
    });
    return Unit::fromX(x);
  }
  // Start from the first term of the complement. p <= 1/2 keeps it away from 0 only for large b.
  double y =
      std::min(a, b) > 10 ? std::min(other, 0.5) : std::min(0.5, std::exp((std::log1p(-p) - logInverseBeta(b, a)) / b));
  if (y * (a + 1) < 0.1 * kEps) return {1 - y, y};
  y = solveLog(y, 0, 0.5, false, [&](double w, double& f, double& g) {
    const Unit u{1 - w, w};
    step(u, f, g);
    g /= -u.x;
  });
  return {1 - y, y};
}

inline double betaIncInverse(double y, double a, double b, bool upper) {
  if (std::isnan(y) || std::isnan(a) || std::isnan(b) || std::isinf(a) || std::isinf(b)) return kNaN;
  if (y == 0 || y == 1) return (y == 1) != upper;
  const bool useUpper = (y <= 0.5) == upper;
  const double t = y <= 0.5 ? y : 1 - y;  // exact
  if (useUpper) return betaRoot(t, b, a).y;
  return betaRoot(t, a, b).x;
}

// ---- error functions ----

// exp(x^2) erfc(x). Ref: DLMF 7.12.1.
inline double erfcx(double x) {
  if (x < 25) {
    const double h = x * x, l = std::fma(x, x, -h);
    if (x < -26.7) return kInf;
    return std::exp(h) * (std::erfc(x) * (1 + l));
  }
  const double t = 0.5 / x / x;
  return (1 - t * (1 - 3 * t * (1 - 5 * t * (1 - 7 * t * (1 - 9 * t))))) / x * 0.56418958354775628695;
}

// erfi(x) exp(-x^2) sqrt(pi) / 2. Ref: DLMF 7.6.1, 7.12.1.
inline double dawson(double x) {
  const double z = std::abs(x);
  if (std::isnan(x)) return x;
  double r;
  if (z < 7) {  // the series of exp(-x^2) erfi(x) with positive terms, by its even part
    const double t = z * z;
    double s = 1, u = 1;
    for (int n = 1; n < 300; ++n) {
      u *= t / n;
      const double d = u / (2 * n + 1);
      s += d;
      if (d <= 0.1 * kEps * s) break;
    }
    r = z * s * std::exp(-t) * (1 - std::fma(z, z, -t));
  } else {
    const double t = 0.5 / z / z;
    double s = 1, u = 1;
    for (int n = 1; n < 40; ++n) {
      u *= (2 * n - 1) * t;
      s += u;
      if (u <= 0.1 * kEps * s) break;
    }
    r = s / (2 * z);
  }
  return std::copysign(r, x);
}
inline double erfi(double x) {
  const double z = std::abs(x), h = z * z;
  if (h > 720) return std::copysign(kInf, x);
  const double e = std::exp(h / 2);
  return 1.1283791670955125739 * dawson(x) * e * e * (1 + std::fma(z, z, -h));
}

// The inverse of erfc for 0 < q <= 1 by Newton's method on log erfc, which is concave.
inline double erfcInverse(double q) {
  if (std::isnan(q) || q < 0 || q > 2) return kNaN;
  if (q == 0) return kInf;
  if (q == 2) return -kInf;
  if (q > 1) return -erfcInverse(2 - q);
  if (q == 1) return 0;
  double x;
  if (q > 0.5) {
    x = 0.88622692545275801365 * (1 - q);
  } else {
    const double l = -std::log(q);
    x = std::sqrt(std::max(l - 0.5 * std::log(kPi * l), 0.1));
  }
  const double target = std::log(q);
  for (int k = 0; k < 30; ++k) {
    const double c = erfcx(x);
    double f;  // log(erfc(x) / q)
    if (q > 0.25)
      f = std::log1p((std::erfc(x) - q) / q);
    else
      f = q > 1e-290 ? std::log(std::erfc(x) / q) : std::log(c) - x * x - target;
    const double step = f * c * 0.88622692545275801365;
    x += step;
    if (std::abs(step) <= kEps * x) break;
  }
  return x;
}
inline double erfInverse(double y) {
  const double z = std::abs(y);
  if (!(z <= 1)) return kNaN;
  if (z == 1) return std::copysign(kInf, y);
  if (z > 0.5) return std::copysign(erfcInverse(1 - z), y);  // 1 - z is exact
  if (z < 1e-8) return 0.88622692545275801365 * y;
  double x = 0.88622692545275801365 * z;
  for (int k = 0; k < 20; ++k) {
    const double step = (std::erf(x) - z) * 0.88622692545275801365 * std::exp(x * x);
    const double d = step / (1 + x * step);
    x -= d;
    if (std::abs(d) <= 0.5 * kEps * x) break;
  }
  return std::copysign(x, y);
}

// ---- exponential, sine and cosine integrals ----

// Sum of (-z)^n / (n n!), n >= 1.
inline Cx expintSeries(const Cx& z) {
  Cx s = 0.0, t = 1.0;
  for (int n = 1; n < 500; ++n) {
    t = bessel::mul(t, -z) / double(n);
    const Cx d = t / double(n);
    s += d;
    if (bessel::absMax(d) <= 0.1 * kEps * bessel::absMax(s)) break;
  }
  return s;
}

// E1(z) on the principal branch; for real z < 0 the value below the cut, -Ei(-z) - i pi, unless Im z is -0.
// Ref: DLMF 6.6.2, 6.9.1, 6.12.1.
inline Cx expint(const Cx& z) {
  const double x = z.real(), y = z.imag(), r = std::abs(z);
  if (std::isnan(x) || std::isnan(y)) return kNaN;
  if (z == 0.0) return kInf;
  if (y == 0 && std::isinf(x)) return x > 0 ? Cx(0.0) : Cx(-kInf, -kPi);
  if (std::isinf(r)) return x > 0 || y != 0 ? Cx(0.0) : Cx(kNaN, kNaN);
  if (r > 40) {
    Cx s = 1.0, t = 1.0;
    for (int n = 1; n < 60; ++n) {
      const Cx next = -t * double(n) / z;
      if (bessel::absMax(next) > bessel::absMax(t)) break;
      t = next;
      s += t;
      if (bessel::absMax(t) <= 0.1 * kEps) break;
    }
    const Cx v = bessel::Scaled{s / z, -z, 0}.value();
    if (y == 0 && x < 0) return {v.real(), -kPi};
    return v;
  }
  if (r <= 1 || r + x < 1.5) {
    const Cx v = -expintSeries(z) - (kEuler + (y == 0 ? Cx(std::log(std::abs(x))) : std::log(z)));
    if (y == 0 && x < 0) return {v.real(), -kPi};
    return v;
  }
  Cx b = z + 1.0, c = kInf, d = 1.0 / b, h = d;
  for (int i = 1; i < 5000; ++i) {
    const double an = -double(i) * i;
    b += 2.0;
    d = 1.0 / (an * d + b);
    c = i == 1 ? b : b + an / c;
    const Cx e = bessel::mul(c, d);
    h = bessel::mul(h, e);
    if (bessel::absMax(e - 1.0) <= 0.5 * kEps) break;
  }
  const Cx v = bessel::mul(h, std::exp(-z));
  return y == 0 ? Cx(v.real()) : v;
}

// Ci(z). Ref: DLMF 6.6.6, 6.5.6.
inline Cx cosint(const Cx& z) {
  const double x = z.real(), y = z.imag();
  if (std::isnan(x) || std::isnan(y)) return kNaN;
  if (std::signbit(y)) return std::conj(cosint(std::conj(z)));
  if (std::signbit(x)) return std::conj(cosint(Cx(-x, y))) + Cx(0, kPi);
  if (z == 0.0) return -kInf;
  if (std::isinf(x) && y == 0) return 0.0;
  if (std::abs(z) <= 2) {
    const Cx t = bessel::mul(z, z);
    Cx s = 0.0, u = 1.0;
    for (int n = 1; n < 40; ++n) {
      u = bessel::mul(u, -t) / double((2 * n - 1) * (2 * n));
      const Cx d = u / double(2 * n);
      s += d;
      if (bessel::absMax(d) <= 0.1 * kEps * bessel::absMax(s)) break;
    }
    return kEuler + (y == 0 ? Cx(std::log(x)) : std::log(z)) + s;
  }
  if (y == 0) return -expint(Cx(0, x)).real();
  return -0.5 * (expint(Cx(-y, x)) + expint(Cx(y, -x)));
}

// Si(z). Ref: DLMF 6.6.5, 6.5.5.
inline Cx sinint(const Cx& z) {
  const double x = z.real(), y = z.imag();
  if (std::isnan(x) || std::isnan(y)) return kNaN;
  if (x < 0 || (x == 0 && y < 0)) return -sinint(-z);
  if (std::isinf(x) && y == 0) return kPi / 2;
  if (std::abs(z) <= 3) {
    const Cx t = bessel::mul(z, z);
    Cx s = 1.0, u = 1.0;
    for (int n = 1; n < 50; ++n) {
      u = bessel::mul(u, -t) / double((2 * n) * (2 * n + 1));
      const Cx d = u / double(2 * n + 1);
      s += d;
      if (bessel::absMax(d) <= 0.1 * kEps * bessel::absMax(s)) break;
    }
    return bessel::mul(z, s);
  }
  if (y == 0) return kPi / 2 + expint(Cx(0, x)).imag();
  if (x == 0) return {0.0, -0.5 * (expint(Cx(-y)).real() - expint(Cx(y)).real())};
  const Cx d = expint(Cx(-y, x)) - expint(Cx(y, -x));
  return {kPi / 2 + 0.5 * d.imag(), -0.5 * d.real()};
}

// ---- psi ----

// The Bernoulli numbers B(2k), k >= 1.
static constexpr double kBernoulli[] = {1.0 / 6,         -1.0 / 30,       1.0 / 42,      -1.0 / 30,
                                        5.0 / 66,        -691.0 / 2730,   7.0 / 6,       -3617.0 / 510,
                                        43867.0 / 798.0, -174611.0 / 330, 854513.0 / 138};

// log Gamma(x). The values at small whole numbers are logarithms of exact factorials, the same with every C library.
inline double logGammaReal(double x) {
  if (x >= 1 && x <= 23 && x == std::floor(x)) {
    double f = 1;
    for (double k = 2; k < x; ++k) f *= k;
    return std::log(f);
  }
  return std::lgamma(x);
}

// zeta(k) - 1 for k = 2, 3, ...
inline const std::vector<double>& zetaMinusOne() {
  static const std::vector<double> z = [] {
    std::vector<double> v;
    for (int k = 2; k < 60; ++k) {
      const double n = 100;
      double s = 0;
      for (int j = 99; j >= 2; --j) s += std::pow(double(j), -k);
      // Euler-Maclaurin from n = 100. Ref: DLMF 25.2.9.
      const double p = std::pow(n, -k);
      s += p * n / (k - 1) + p / 2 + p / n * k / 12 - p / (n * n * n) * k * (k + 1.0) * (k + 2.0) / 720 +
           p / std::pow(n, 5) * k * (k + 1.0) * (k + 2.0) * (k + 3.0) * (k + 4.0) / 30240;
      v.push_back(s);
    }
    return v;
  }();
  return z;
}
// psi(1 + w) for |w| <= 1. Ref: DLMF 5.7.4.
inline double psiNearOne(double w) {
  const auto& c = zetaMinusOne();
  double s = 0;
  for (int k = int(c.size()) - 1; k >= 0; --k) s = c[size_t(k)] - w * s;
  return w * (1 / (1 + w) + s) - kEuler;
}

// The logarithmic derivative of the gamma function. Ref: DLMF 5.5.2, 5.5.4, 5.11.2.
template <typename T>
T psi(T z) {
  const double x = std::real(z), y = std::imag(z);
  if (std::isnan(x) || std::isnan(y)) return T(kNaN);
  if (std::isinf(x) && y == 0) return T(x);
  if (y == 0 && x <= 0 && x == std::floor(x)) return T(-kInf);
  if constexpr (std::is_same_v<T, double>) {
    if (x > -5 && x <= 2) {  // by the recurrence and the series at 1
      double shift = 0, w = x - 1;
      for (; w < -0.55; w += 1) shift += 1 / (w + 1);
      return psiNearOne(w) - shift;
    }
  }
  if constexpr (std::is_same_v<T, Cx>)
    if (x == 0 && y != 0) return psi(1.0 + z) + Cx(0, 1 / y);  // -1 / z has no real part
  if (x < 0) {
    double s, c;
    bessel::sinCosPi(x, s, c);
    T cot;
    if constexpr (std::is_same_v<T, Cx>) {
      // cot(pi z) = (sin(2 pi x) - i sinh(2 pi y)) / (cosh(2 pi y) - cos(2 pi x))
      const double t = std::tanh(kPi * y);
      cot = y == 0 ? Cx(c / s) : Cx(s * c * (1 - t * t), -t) / (s * s + c * c * t * t);
    } else {
      cot = c / s;
    }
    return psi(1.0 - z) - kPi * cot;
  }
  T shift = 0;
  for (; std::abs(z) < 10; z += 1.0) shift += 1.0 / z;
  const T t = 1.0 / (z * z);
  T s = 0;
  for (int k = int(std::size(kBernoulli)); k >= 1; --k) s = s * t + kBernoulli[k - 1] / (2 * k);
  return std::log(z) - 0.5 / z - s * t - shift;
}

// The derivative of order k >= 1 of psi, for x >= 0, as a Hurwitz zeta function. Ref: DLMF 25.11.12, 25.11.28.
inline double polygamma(double k, double x) {
  if (std::isnan(x)) return kNaN;
  const double sign = std::fmod(k, 2) == 1 ? 1 : -1, s = k + 1;
  if (x == 0) return sign * kInf;
  if (std::isinf(x)) return 0;
  if (k > 1e6) return sign * std::exp(std::lgamma(s) - s * std::log(x));  // in practice 0 or Inf
  // Everything is relative to x^(-s).
  double sum = 0, w = x;
  const double from = 10 + k;
  for (; w < from; ++w) {
    const double t = std::pow(x / w, s);
    sum += t;
    if (t < 0.01 * kEps * sum) break;
  }
  const double tail = std::pow(x / w, s);
  double corr = 0, u = s / (2 * w);  // (s)_(2j-1) / ((2j)! w^(2j-1))
  for (int j = 1; j <= int(std::size(kBernoulli)); ++j) {
    corr += kBernoulli[j - 1] * u;
    u *= (s + 2 * j - 1) * (s + 2 * j) / ((2 * j + 1) * (2 * j + 2) * w * w);
  }
  if (w >= from) sum += tail * (w / k + 0.5 + corr);
  const double l =
      k > 150 || x < 1e-3 || x > 1e3 ? std::exp(std::lgamma(s) - s * std::log(x)) : std::tgamma(s) * std::pow(x, -s);
  return sign * l * sum;
}

// ---- Jacobi elliptic functions ----

struct Elliptic {
  Cx sn, cn, dn;
};

// Landen's transformation on the cotangent of the amplitude, which keeps a small relative error of cn and dn for m
// near 1. Ref: Bulirsch, Numer. Math. 7 (1965) 78. https://doi.org/10.1007/BF01397975
inline void ellipjReal(double u, double m, double m1, double& sn, double& cn, double& dn) {
  if (std::isnan(u) || std::isinf(u) || !(m >= 0 && m <= 1)) {
    sn = cn = dn = kNaN;
    return;
  }
  if (m1 == 0) {
    sn = std::tanh(u), cn = dn = 1 / std::cosh(u);
    return;
  }
  double a[40], g[40], mean = 1, geo = std::sqrt(m1), last = 1;
  int n = 0;
  for (;; ++n) {
    a[n] = mean;
    g[n] = geo;
    last = 0.5 * (mean + geo);
    if (std::abs(mean - geo) <= 1e-9 * mean || n == 39) break;
    geo = std::sqrt(geo * mean);
    mean = last;
  }
  sn = std::sin(last * u);
  cn = std::cos(last * u);
  dn = 1;
  if (sn == 0) return;
  double t = cn / sn, c = last * t;
  for (; n >= 0; --n) {
    t *= c;
    c *= dn;
    dn = (g[n] + t) / (a[n] + t);
    t = c / a[n];
  }
  sn = std::copysign(1 / std::sqrt(c * c + 1), sn);
  cn = c * sn;
}

// Ref: Abramowitz & Stegun, Handbook of Mathematical Functions (1964), 16.21.
inline Elliptic ellipj(const Cx& u, double m) {
  double s, c, d;
  ellipjReal(u.real(), m, 1 - m, s, c, d);
  if (u.imag() == 0) return {s, c, d};
  double s1, c1, d1;
  ellipjReal(u.imag(), 1 - m, m, s1, c1, d1);
  const double q = c1 * c1 + m * s * s * s1 * s1;
  return {Cx(s * d1, c * d * s1 * c1) / q, Cx(c * c1, -s * d * s1 * d1) / q, Cx(d * c1 * d1, -m * s * c * s1) / q};
}

// ---- integers ----

// a * b mod m, also where the compiler has no 128-bit integers.
inline uint64_t mulMod(uint64_t a, uint64_t b, uint64_t m) {
#ifdef __SIZEOF_INT128__
  __extension__ typedef unsigned __int128 Wide;
  return uint64_t(Wide(a) * b % m);
#else
  uint64_t r = 0;
  for (a %= m; b; b >>= 1) {
    if (b & 1) r = r >= m - a ? r - (m - a) : r + a;
    a = a >= m - a ? a - (m - a) : a + a;
  }
  return r;
#endif
}
inline uint64_t powMod(uint64_t a, uint64_t e, uint64_t m) {
  uint64_t r = 1 % m;
  for (a %= m; e; e >>= 1) {
    if (e & 1) r = mulMod(r, a, m);
    a = mulMod(a, a, m);
  }
  return r;
}

// Strong pseudoprime tests to the first twelve prime bases decide every 64-bit number.
// Ref: Sorenson & Webster, Math. Comput. 86 (2017) 985. https://doi.org/10.1090/mcom/3134
inline bool isPrime(uint64_t n) {
  static constexpr uint64_t bases[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};
  if (n < 2) return false;
  for (uint64_t p : bases)
    if (n % p == 0) return n == p;
  if (n < 41 * 41) return true;
  uint64_t d = n - 1;
  int s = 0;
  for (; d % 2 == 0; d /= 2) ++s;
  for (uint64_t p : bases) {
    uint64_t x = powMod(p, d, n);
    if (x == 1 || x == n - 1) continue;
    bool composite = true;
    for (int k = 1; k < s && composite; ++k) {
      x = mulMod(x, x, n);
      composite = x != n - 1;
    }
    if (composite) return false;
  }
  return true;
}

inline uint64_t gcd64(uint64_t a, uint64_t b) {
  while (b) {
    const uint64_t t = a % b;
    a = b;
    b = t;
  }
  return a;
}

// A proper factor of an odd composite number. Ref: Brent, BIT 20 (1980) 176. https://doi.org/10.1007/BF01933190
inline uint64_t findFactor(uint64_t n) {
  auto add = [n](uint64_t a, uint64_t b) { return a >= n - b ? a - (n - b) : a + b; };
  for (uint64_t c = 1;; ++c) {
    uint64_t y = 2, x = 2, saved = 2, g = 1, q = 1;
    for (uint64_t r = 1; g == 1; r *= 2) {
      x = y;
      for (uint64_t i = 0; i < r; ++i) y = add(mulMod(y, y, n), c);
      for (uint64_t k = 0; k < r && g == 1; k += 128) {
        saved = y;
        for (uint64_t i = 0; i < std::min<uint64_t>(128, r - k); ++i) {
          y = add(mulMod(y, y, n), c);
          q = mulMod(q, x > y ? x - y : y - x, n);
        }
        g = gcd64(q, n);
      }
    }
    if (g == n) {
      do {
        saved = add(mulMod(saved, saved, n), c);
        g = gcd64(x > saved ? x - saved : saved - x, n);
      } while (g == 1);
    }
    if (g != n) return g;
  }
}

// The prime factors of n in ascending order; {n} for n < 4.
inline std::vector<uint64_t> factorize(uint64_t n) {
  std::vector<uint64_t> out;
  if (n < 4) return {n};
  for (uint64_t p = 2; p < 1000 && p * p <= n; p += p == 2 ? 1 : 2)
    while (n % p == 0) {
      out.push_back(p);
      n /= p;
    }
  std::vector<uint64_t> todo;
  if (n > 1) todo.push_back(n);
  while (!todo.empty()) {
    const uint64_t m = todo.back();
    todo.pop_back();
    if (isPrime(m)) {
      out.push_back(m);
      continue;
    }
    const uint64_t f = findFactor(m);
    todo.push_back(f);
    todo.push_back(m / f);
  }
  std::sort(out.begin(), out.end());
  return out;
}

// The primes up to n with the sieve of Eratosthenes on odd numbers.
inline std::vector<uint64_t> primesUpTo(uint64_t n) {
  std::vector<uint64_t> out;
  if (n < 2) return out;
  out.push_back(2);
  const size_t half = size_t((n - 1) / 2);  // position k stands for 2k + 3
  std::vector<char> composite(half, 0);
  for (size_t k = 0; k < half; ++k) {
    if (composite[k]) continue;
    const uint64_t p = 2 * uint64_t(k) + 3;
    out.push_back(p);
    if (p > n / p) {
      for (++k; k < half; ++k)
        if (!composite[k]) out.push_back(2 * uint64_t(k) + 3);
      break;
    }
    pollInterrupt();
    for (uint64_t m = (p * p - 3) / 2; m < half; m += p) composite[size_t(m)] = 1;
  }
  return out;
}

}  // namespace special
}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_SpecialFunctions_H
