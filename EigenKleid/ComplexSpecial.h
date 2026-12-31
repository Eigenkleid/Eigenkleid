// EigenKleid: error functions and gamma functions of complex arguments.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_ComplexSpecial_H
#define EigenKleid_ComplexSpecial_H

#include "SpecialFunctions.h"

namespace EigenKleid {
namespace internal {
namespace special {

static constexpr double kTwoOverRootPi = 1.1283791670955125739;

// exp(s z^2) for s = 1 or -1, with the rounding errors of the square.
inline Cx expSquare(const Cx& z, double s) {
  const double x = z.real(), y = z.imag();
  if (std::isnan(x) || std::isnan(y)) return {kNaN, kNaN};
  const double xx = x * x, yy = y * y, re = xx - yy;
  if (std::isinf(re) || std::isnan(re)) {
    if (std::isinf(x) && !std::isinf(y)) return s < 0 ? Cx(0.0) : (y == 0 ? Cx(kInf) : Cx(kNaN, kNaN));
    if (std::isinf(y) && !std::isinf(x)) return s > 0 ? Cx(0.0) : (x == 0 ? Cx(kInf) : Cx(kNaN, kNaN));
    if (std::isnan(re)) return {kNaN, kNaN};
  }
  // re + low is x^2 - y^2 to about twice the precision.
  const double t = re - xx, sum = (xx - (re - t)) + (-yy - t);
  const double low = (std::isfinite(sum) ? sum : 0) + std::fma(x, x, -xx) - std::fma(y, y, -yy);
  const double im = 2 * x * y, imLow = 2 * std::fma(x, y, -x * y);
  const double m = std::exp(s * re / 2);  // in two factors, so that a product near the limits stays finite
  if (m == 0) return 0.0;
  const Cx unit =
      y == 0 || x == 0 ? Cx(1.0) : Cx(std::cos(im) - imLow * std::sin(im), s * (std::sin(im) + imLow * std::cos(im)));
  const Cx r = (unit * (1 + s * low)) * m;
  return {r.real() * m, r.imag() * m};
}

// w(z) = exp(-z^2) erfc(-i z) for Re z >= 0 and Im z >= 0, by the trapezoidal rule with a correction for the poles.
// Ref: Al Azah & Chandler-Wilde, SIAM J. Numer. Anal. 59 (2021) 2346.
// https://doi.org/10.1137/20m1373037
inline Cx faddeevaQuadrant(const Cx& z) {
  static constexpr int n = 11;
  static const double h = std::sqrt(kPi / (n + 1));
  const double x = z.real(), y = z.imag();
  if (std::isinf(x) || std::isinf(y)) return 0.0;
  if (std::max(x, y) > 1e8) return Cx(0, 1) / (z * 1.7724538509055160273);
  const Cx front = Cx(0, 2 * h / kPi) * z;
  const double cell = x / h - std::floor(x / h);
  const bool plain = y >= std::max(x, kPi / h), centered = !plain && y < x && cell >= 0.25 && cell <= 0.75;
  Cx s = 0.0;
  if (centered) {  // nodes k h
    for (int k = n; k >= 1; --k) {
      const double t = k * h;
      s += std::exp(-t * t) / ((z - t) * (z + t));
    }
    s = front * s + Cx(0, h / kPi) / z;
  } else {  // nodes (k + 1/2) h
    for (int k = n; k >= 0; --k) {
      const double t = (k + 0.5) * h;
      s += std::exp(-t * t) / ((z - t) * (z + t));
    }
    s = front * s;
  }
  if (plain) return s;
  const double grow = std::exp(2 * kPi * y / h), a = 2 * kPi * cell;  // exp(-2 pi i z / h)
  const Cx e(grow * std::cos(a), -grow * std::sin(a));
  return s + 2.0 * expSquare(z, -1) / (centered ? 1.0 - e : 1.0 + e);
}
inline Cx faddeeva(const Cx& z) {
  const double x = z.real(), y = z.imag();
  if (std::isnan(x) || std::isnan(y)) return {kNaN, kNaN};
  if (y < 0) return 2.0 * expSquare(z, -1) - faddeeva(-z);
  if (x < 0) return std::conj(faddeevaQuadrant(Cx(-x, y)));
  return faddeevaQuadrant(z);
}

// Sum of (s z^2)^n / (n! (2 n + 1)), times z: erf for s = -1 and erfi for s = 1, without 2 / sqrt(pi). Ref: DLMF 7.6.1.
inline Cx errorSeries(const Cx& z, double s) {
  const Cx t = s * z * z;
  Cx sum = 1.0, u = 1.0;
  for (int n = 1; n < 60; ++n) {
    u *= t / double(n);
    const Cx d = u / double(2 * n + 1);
    sum += d;
    if (bessel::absMax(d) <= 0.1 * kEps * bessel::absMax(sum)) break;
  }
  return z * sum;
}

inline Cx erfcx(const Cx& z) { return z.imag() == 0 ? Cx(erfcx(z.real())) : faddeeva(Cx(-z.imag(), z.real())); }
inline Cx erfc(const Cx& z);
inline Cx erf(const Cx& z) {
  const double x = z.real(), y = z.imag();
  if (y == 0) return {std::erf(x), y};
  if (x == 0) return {x, erfi(y)};
  if (std::norm(z) < 1) return kTwoOverRootPi * errorSeries(z, -1);
  return x < 0 ? erfc(-z) - 1.0 : 1.0 - erfc(z);
}
inline Cx erfc(const Cx& z) {
  const double x = z.real(), y = z.imag();
  if (y == 0) return {std::erfc(x), -y};
  if (x == 0) return {1.0, -erfi(y)};
  if (std::norm(z) < 0.25) return 1.0 - kTwoOverRootPi * errorSeries(z, -1);
  if (x < 0) return 2.0 - erfc(-z);
  return expSquare(z, -1) * faddeeva(Cx(-y, x));
}
inline Cx erfi(const Cx& z) {
  const Cx r = erf(Cx(-z.imag(), z.real()));  // -i erf(i z)
  return {r.imag(), -r.real()};
}
inline Cx dawson(const Cx& z) {
  if (z.imag() == 0) return {dawson(z.real()), z.imag()};
  if (z.imag() < 0 || (z.imag() == 0 && z.real() < 0)) return -dawson(-z);
  if (std::norm(z) < 1) return expSquare(z, -1) * errorSeries(z, 1);
  const Cx d = expSquare(z, -1) - faddeeva(z);  // times i sqrt(pi) / 2
  return Cx(-d.imag(), d.real()) * 0.88622692545275801365;
}

// ---- gamma ----

// log Gamma(1 + w) for |w| <= 1. Ref: DLMF 5.7.3.
inline Cx logGammaNearOne(const Cx& w) {
  const auto& c = zetaMinusOne();
  Cx s = 0.0;
  for (int k = int(c.size()) - 1; k >= 0; --k) s = s * -w + c[size_t(k)] / double(k + 2);
  // -log(1 + w) + w (1 - euler) + the sum with zeta(k) - 1
  const double x = w.real(), y = w.imag();
  const Cx l(x < -0.5 ? std::log(std::hypot(1 + x, y)) : 0.5 * std::log1p(2 * x + (x * x + y * y)),
             std::atan2(y, 1 + x));
  return -l + w * (1 - kEuler) + w * w * s;
}
// The branch that is real on the positive axis, with a cut on the negative axis.
// Ref: Hare, J. Algorithms 25 (1997) 221.
// https://doi.org/10.1006/jagm.1997.0881
inline Cx logGamma(const Cx& z) {
  const double x = z.real(), y = z.imag();
  if (std::isnan(x) || std::isnan(y)) return {kNaN, kNaN};
  if (std::signbit(y)) return std::conj(logGamma(std::conj(z)));
  if (y == 0 && x > 0) return {logGammaReal(x), 0};
  if (y == 0 && x == std::floor(x)) return kInf;
  if (std::isinf(x) || std::isinf(y))
    return x == kInf && y == 0 ? Cx(kInf) : (x == -kInf ? Cx(-kInf, -kInf) : Cx(-kInf, kInf));
  if (x < 0.5 && std::norm(z) <= 1) return logGammaNearOne(z) - std::log(z);
  if (x >= 0.5 && x <= 1.5 && std::norm(z - 1.0) <= 1) return logGammaNearOne(z - 1.0);
  if (std::norm(z - 2.0) <= 1) {
    const double u = x - 2;
    return logGammaNearOne(z - 2.0) + Cx(0.5 * std::log1p(2 * u + (u * u + y * y)), std::atan2(y, x - 1));
  }
  if (x > 1 && x < 8 && y <= 0.8) return logGamma(z - 1.0) + std::log(z - 1.0);
  if (x < 0.5 && y < 20) {
    // log sin(pi z) = -i pi (z - 1/2) - log 2 + log(1 - exp(2 pi i z)) in the upper half plane. Ref: DLMF 5.5.3.
    double s, c;
    bessel::sinCosPi(x, s, c);
    const double q = std::exp(-2 * kPi * y), m = -std::expm1(-2 * kPi * y);
    const Cx one(m + 2 * q * s * s, -2 * q * s * c);  // 1 - exp(2 pi i z)
    const Cx logSine = Cx(kPi * y - 0.69314718055994530942, -kPi * (x - 0.5)) + std::log(one);
    return 1.1447298858494001741 - logSine - logGamma(1.0 - z);
  }
  // Up to |z| >= 10, where the asymptotic series is exact. The logarithm of the product needs the count of its turns.
  Cx w = z, product = 1.0;
  double turn = 0;
  for (; std::norm(w) < 100; w += 1.0) {
    product *= w;
    turn += std::arg(w);
  }
  const Cx t = 1.0 / (w * w);
  Cx s = 0.0;
  for (int k = int(std::size(kStirling)) - 1; k >= 0; --k) s = s * t + kStirling[k];
  return (w - 0.5) * std::log(w) - w + 0.91893853320467274178 + s / w - Cx(std::log(std::abs(product)), turn);
}
inline Cx gamma(const Cx& z) {
  const double x = z.real(), y = z.imag();
  if (y == 0) return {std::tgamma(x), y};
  if (std::isnan(x) || std::isnan(y) || std::isinf(x) || std::isinf(y)) return {kNaN, kNaN};
  if (std::abs(y) <= 0.8 && x > -8 && x < 8) {  // from the strip around 1, where the logarithm is small
    Cx w = z, up = 1.0, down = 1.0;
    for (; w.real() > 1.5; w -= 1.0) up *= w - 1.0;
    for (; w.real() < 0.5; w += 1.0) down *= w;
    return std::exp(logGammaNearOne(w - 1.0)) * up / down;
  }
  if (x < 0.5) {  // Ref: DLMF 5.5.3
    if (std::abs(y) > 200) return std::exp(logGamma(z));
    double s, c;
    bessel::sinCosPi(x, s, c);
    const Cx sine(s * std::cosh(kPi * y), c * std::sinh(kPi * y));
    return kPi / (sine * gamma(1.0 - z));
  }
  Cx w = z, product = 1.0;
  for (; std::norm(w) < 100; w += 1.0) product *= w;
  const Cx t = 1.0 / (w * w);
  Cx s = 0.0;
  for (int k = int(std::size(kStirling)) - 1; k >= 0; --k) s = s * t + kStirling[k];
  // In two factors, since w^(w - 1/2) can exceed the range where the result does not.
  const Cx half = std::exp(0.5 * ((w - 0.5) * std::log(w) - w + s / w));
  return half / product * half * 2.5066282746310005024;
}

}  // namespace special
}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_ComplexSpecial_H
