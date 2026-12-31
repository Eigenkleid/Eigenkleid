// EigenKleid: Bessel functions of real order and complex argument, and Airy functions.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Bessel_H
#define EigenKleid_Bessel_H

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace internal {
namespace bessel {

using Cx = std::complex<double>;

static constexpr double kPi = 3.14159265358979323846;
static constexpr double kEps = std::numeric_limits<double>::epsilon();
static constexpr double kInf = std::numeric_limits<double>::infinity();
static constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

// sin(pi x) and cos(pi x), exact at the multiples of 1/2.
inline void sinCosPi(double x, double& s, double& c) {
  if (!std::isfinite(x)) {
    s = c = kNaN;
    return;
  }
  const double r = std::remainder(x, 2.0);  // exact, in [-1, 1]
  const double q = std::nearbyint(2 * r);
  const double t = (r - q / 2) * kPi, a = std::sin(t), b = std::cos(t);
  switch (int(q) & 3) {
    case 0:
      s = a, c = b;
      break;
    case 1:
      s = b, c = -a;
      break;
    case 2:
      s = -a, c = -b;
      break;
    default:
      s = -b, c = a;
      break;
  }
  s += 0.0;
  c += 0.0;
}
inline Cx cisPi(double x) {
  double s, c;
  sinCosPi(x, s, c);
  return {c, s};
}
// Product without the special treatment of infinities in std::complex.
inline Cx mul(const Cx& a, const Cx& b) {
  return {a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real()};
}
inline Cx timesI(const Cx& a) { return {-a.imag(), a.real()}; }
inline Cx scaleBy(const Cx& a, long n) {
  const int k = int(std::clamp(n, -5000L, 5000L));
  return {std::scalbn(a.real(), k), std::scalbn(a.imag(), k)};
}
inline double absMax(const Cx& a) { return std::max(std::abs(a.real()), std::abs(a.imag())); }

// The number v * 2^n * exp(e). The large exponents of these functions stay separate until the end, where a scaled
// result cancels them exactly.
struct Scaled {
  Cx v = 0.0;
  Cx e = 0.0;
  long n = 0;

  void normalize() {
    const double m = absMax(v);
    if (m == 0 || !std::isfinite(m)) return;
    const int k = std::ilogb(m);
    v = scaleBy(v, -k);
    n += k;
  }
  // The value of this number times exp(extra).
  Cx value(const Cx& extra = 0.0) const {
    static constexpr double kLn2Hi = 6.93147180369123816490e-01, kLn2Lo = 1.90821492927058770002e-10;
    const Cx s = e + extra;
    if (v == 0.0) return 0.0;
    if (std::isnan(s.real()) || std::isnan(s.imag())) return {kNaN, kNaN};
    const double x = std::clamp(s.real(), -1e8, 1e8);  // far beyond overflow and underflow
    const double k = std::nearbyint(x / 0.693147180559945309417);
    const double r = std::exp((x - k * kLn2Hi) - k * kLn2Lo);
    Cx t = v * r;
    if (s.imag() != 0) t = mul(t, Cx(std::cos(s.imag()), std::sin(s.imag())));
    return scaleBy(t, n + long(k));
  }
  Scaled times(const Cx& c) const {
    Scaled r = *this;
    r.v = mul(v, c);
    return r;
  }
  Scaled conj() const { return {std::conj(v), std::conj(e), n}; }
};

inline Scaled add(Scaled a, Scaled b) {
  a.normalize();
  b.normalize();
  if (a.v == 0.0) return b;
  if (b.v == 0.0) return a;
  const double d = (b.e.real() - a.e.real()) + double(b.n - a.n) * 0.693147180559945309417;
  if (d > 0) std::swap(a, b);
  Scaled t = b;
  t.n -= a.n;
  a.v += t.value(-a.e);
  return a;
}

// Taylor coefficients of 1 / Gamma(1 + x). Ref: DLMF 5.7.1.
static constexpr double kRecipGamma[] = {1.0,
                                         0.57721566490153286061,
                                         -0.65587807152025388108,
                                         -0.042002635034095235529,
                                         0.1665386113822914895,
                                         -0.042197734555544336748,
                                         -0.0096219715278769735621,
                                         0.0072189432466630995424,
                                         -0.0011651675918590651121,
                                         -0.00021524167411495097282,
                                         0.00012805028238811618615,
                                         -0.000020134854780788238656,
                                         -1.2504934821426706573e-6,
                                         1.1330272319816958824e-6,
                                         -2.0563384169776071035e-7,
                                         6.1160951044814158179e-9,
                                         5.0020076444692229301e-9,
                                         -1.1812745704870201446e-9,
                                         1.0434267116911005105e-10,
                                         7.782263439905071254e-12,
                                         -3.6968056186422057082e-12,
                                         5.100370287454475979e-13,
                                         -2.0583260535665067832e-14};

// 1 / Gamma(1 + x) = even(x) + x odd(x) for |x| <= 1/2.
inline void recipGammaParts(double x, double& even, double& odd) {
  const double t = x * x;
  even = odd = 0;
  for (int k = int(std::size(kRecipGamma)) - 1; k >= 0; --k) {
    if (k % 2)
      odd = odd * t + kRecipGamma[k];
    else
      even = even * t + kRecipGamma[k];
  }
}

struct Pair {
  Scaled a, b;  // orders nu and nu + 1
};

// K of the orders mu and mu + 1 for |mu| <= 1/2 and |z| <= 2, z in the right half-plane.
// Ref: Temme, J. Comput. Phys. 19 (1975) 324. https://doi.org/10.1016/0021-9991(75)90082-0
inline Pair kSeries(double mu, const Cx& z) {
  double even, odd;
  recipGammaParts(mu, even, odd);
  const Cx l = 0.693147180559945309417 - std::log(z), s = mu * l;
  double sp, cp;
  sinCosPi(mu, sp, cp);
  const double fact = mu == 0 ? 1.0 : kPi * mu / sp;
  const Cx shc = std::abs(s) < 1e-3 ? 1.0 + s * s / 6.0 * (1.0 + s * s / 20.0) : std::sinh(s) / s;
  Cx f = fact * (std::cosh(s) * -odd + shc * l * even);
  const Cx es = std::exp(s);
  Cx p = 0.5 * es / (even + mu * odd), q = 0.5 / es / (even - mu * odd);
  const Cx t = 0.25 * mul(z, z);
  Cx c = 1.0, sum = f, sum1 = p;
  for (int k = 1; k < 100; ++k) {
    f = (double(k) * f + p + q) / (double(k) * k - mu * mu);
    p /= k - mu;
    q /= k + mu;
    c = mul(c, t) / double(k);
    const Cx d = mul(c, f), d1 = mul(c, p - double(k) * f);
    sum += d;
    sum1 += d1;
    if (absMax(d) <= 0.25 * kEps * absMax(sum) && absMax(d1) <= 0.25 * kEps * absMax(sum1)) break;
  }
  return {{sum, 0.0, 0}, {mul(sum1, 2.0 / z), 0.0, 0}};
}

// K of the orders mu and mu + 1 for |mu| <= 1/2 and |z| > 2 by a continued fraction and the sum that normalizes it.
// Ref: Temme (1975). Thompson & Barnett, Comput. Phys. Commun. 47 (1987) 245.
// https://doi.org/10.1016/0010-4655(87)90111-1
inline Pair kFraction(double mu, const Cx& z) {
  const double a1 = 0.25 - mu * mu;
  Cx b = 2.0 * (1.0 + z), d = 1.0 / b, delta = d, h = d;
  Cx q1 = 0.0, q2 = 1.0, q = a1;
  double a = -a1, c = a1;
  Cx s = 1.0 + q * delta;
  for (int i = 2; i < 2000; ++i) {
    a -= 2 * (i - 1);
    c = -a * c / i;
    const Cx next = (q1 - mul(b, q2)) / a;
    q1 = q2;
    q2 = next;
    q += c * next;
    b += 2.0;
    d = 1.0 / (b + a * d);
    delta = mul(mul(b, d) - 1.0, delta);
    h += delta;
    const Cx ds = mul(q, delta);
    s += ds;
    if (absMax(ds) <= 0.25 * kEps * absMax(s) && absMax(delta) <= 0.25 * kEps * absMax(h)) break;
  }
  const Cx k = std::sqrt(kPi / 2 / z) / s;
  return {{k, -z, 0}, {mul(k, (mu + 0.5 + z - a1 * h) / z), -z, 0}};
}

// Sums of the asymptotic expansions for large |z|: 'plus' belongs to K and 'minus' to the growing part of I.
// Returns false when they do not reach full accuracy. Ref: DLMF 10.40(i).
inline bool hankelSums(double nu, const Cx& z, Cx& plus, Cx& minus) {
  const double az = std::abs(z);
  if (az < 18 || std::abs(4 * nu * nu - 1) > 8 * az) return false;
  const Cx w = 0.125 / z;
  Cx t = 1.0;
  plus = minus = 1.0;
  double last = kInf;
  for (int k = 1; k < 100; ++k) {
    t = mul(t, w) * ((2 * nu - (2 * k - 1)) * (2 * nu + (2 * k - 1)) / k);
    const double m = absMax(t);
    plus += t;
    minus += k % 2 ? -t : t;
    if (m <= 0.25 * kEps) return true;
    if (m > last) return false;
    last = m;
  }
  return false;
}

// Coefficients of the polynomials u_k: u[k][j] belongs to p^(k + 2j). Ref: DLMF 10.41(ii).
static constexpr int kDebyeTerms = 18;
inline const std::array<std::array<double, kDebyeTerms>, kDebyeTerms>& debyeTable() {
  static const auto table = [] {
    std::array<std::array<double, kDebyeTerms>, kDebyeTerms> u{};
    u[0][0] = 1;
    for (int k = 0; k + 1 < kDebyeTerms; ++k)
      for (int j = 0; j <= k; ++j) {
        const double c = u[size_t(k)][size_t(j)], m = k + 2 * j;
        u[size_t(k + 1)][size_t(j)] += c * (m / 2 + 0.125 / (m + 1));
        u[size_t(k + 1)][size_t(j + 1)] -= c * (m / 2 + 0.625 / (m + 3));
      }
    return u;
  }();
  return table;
}

// Uniform expansions for large orders, for Re z >= 0 and Im z >= 0. Returns false near the turning point z = i nu,
// where they do not reach full accuracy. Ref: DLMF 10.41(ii), 10.41(iii).
struct Debye {
  Cx nuEta, factor, plus, minus;  // factor = (1 + (z / nu)^2)^(-1/4)
  bool twoTerms = false;          // I has also the decaying exponential

  bool init(double nu, const Cx& z) {
    if (nu < 20) return false;
    const double x = z.real(), y = z.imag();
    const Cx w = mul(Cx((nu - y) / nu, x / nu), Cx((nu + y) / nu, -x / nu));
    if (w == 0.0) return false;
    const Cx s = std::sqrt(w), p = 1.0 / s, p2 = 1.0 / w;
    if (std::pow(std::abs(p), 3) > nu) return false;
    const auto& u = debyeTable();
    plus = minus = 1.0;
    Cx f = 1.0;
    double last = kInf;
    bool ok = false;
    for (int k = 1; k < kDebyeTerms && !ok; ++k) {
      f = mul(f, p) / nu;
      Cx t = u[size_t(k)][size_t(k)];
      for (int j = k - 1; j >= 0; --j) t = mul(t, p2) + u[size_t(k)][size_t(j)];
      t = mul(t, f);
      const double m = absMax(t);
      minus += t;
      plus += k % 2 ? -t : t;
      ok = m <= 0.25 * kEps;
      if (!ok && k > 3 && m > 4 * last) return false;
      last = m;
    }
    if (!ok) return false;
    const Cx eta = s + (std::log(z) - std::log(nu + nu * s));
    nuEta = nu * eta;
    factor = std::sqrt(p);
    twoTerms = eta.imag() > kPi / 2;
    return true;
  }
};

// K of the orders nu and nu + 1, nu >= 0, for Re z >= 0. Forward recurrence is stable for K.
inline Pair kPair(double nu, const Cx& z) {
  if (nu > 1e8) return {{kNaN, 0.0, 0}, {kNaN, 0.0, 0}};  // too many steps
  const double steps = std::nearbyint(nu), mu = nu - steps;
  Pair r;
  Cx p, m, p1;
  if (std::abs(z) <= 2) {
    r = kSeries(mu, z);
  } else if (hankelSums(mu, z, p, m) && hankelSums(mu + 1, z, p1, m)) {
    const Cx f = std::sqrt(kPi / 2 / z);
    r = {{mul(f, p), -z, 0}, {mul(f, p1), -z, 0}};
  } else {
    r = kFraction(mu, z);
  }
  if (steps == 0) return r;
  Cx a = r.a.v, b = r.b.v;
  long n = 0;
  const Cx w = 2.0 / z;
  for (double k = 1; k <= steps; ++k) {
    const Cx next = mul(w * (mu + k), b) + a;
    a = b;
    b = next;
    if (absMax(b) > 1e100) {
      a = scaleBy(a, -300);
      b = scaleBy(b, -300);
      n += 300;
    }
  }
  return {{a, r.a.e, n}, {b, r.a.e, n}};
}

// (x 2^shift)^nu for x > 0 and nu >= 0 with a separate binary exponent.
inline Scaled realPower(double x, double nu, int shift = 0) {
  int k;
  double m = std::frexp(x, &k);
  k += shift;
  if (m < 0.70710678118654752) m *= 2, --k;
  const double p = k * nu, lost = std::fma(double(k), nu, -p), n = std::nearbyint(p);
  return {std::pow(m, nu) * std::exp2((p - n) + lost), 0.0, long(std::clamp(n, -1e15, 1e15))};
}

// K of the order nu >= 0 for Re z >= 0 and Im z >= 0.
inline Scaled kRight(double nu, const Cx& z) {
  Cx p, m;
  if (hankelSums(nu, z, p, m)) return {mul(std::sqrt(kPi / 2 / z), p), -z, 0};
  Debye d;
  const double az = std::abs(z);
  if (az < 1e-150 && nu >= 0.5 && nu <= 150) {  // the leading term. Ref: DLMF 10.30.2.
    const Scaled t = realPower(az, nu, -1);
    const double angle = -nu * std::arg(z);
    return {0.5 * std::tgamma(nu) / t.v.real() * Cx(std::cos(angle), std::sin(angle)), 0.0, -t.n};
  }
  if ((az > 2 || nu > 150) && d.init(nu, z)) return {mul(d.factor, d.plus) * std::sqrt(kPi / 2 / nu), -d.nuEta, 0};
  return kPair(nu, z).a;
}

// I of the order nu >= 0 for Re z >= 0 and Im z >= 0, z != 0.
inline Scaled iRight(double nu, const Cx& z) {
  const double az = std::abs(z);
  if (nu <= 150 && (az <= 2 || az * az / 4 <= nu + 1)) {  // power series. Ref: DLMF 10.25.2.
    const Cx t = 0.25 * mul(z, z);
    Cx c = 1.0, sum = 1.0;
    for (int k = 1; k < 200; ++k) {
      c = mul(c, t) / (k * (nu + k));
      sum += c;
      if (absMax(c) <= 0.25 * kEps * absMax(sum)) break;
    }
    Scaled r = realPower(az, nu, -1);
    r.v = sum * (r.v.real() / std::tgamma(nu + 1));
    const double angle = std::arg(z);
    if (angle == kPi / 2)
      r.v = mul(r.v, cisPi(nu / 2));
    else if (angle != 0)
      r.v = mul(r.v, Cx(std::cos(nu * angle), std::sin(nu * angle)));
    return r;
  }
  // Large argument, both exponentials. Ref: DLMF 10.40.5.
  auto large = [&](double order, Scaled& r) {
    Cx p, m;
    if (!hankelSums(order, z, p, m)) return false;
    const Cx f = std::sqrt(0.5 / kPi / z);
    r = {mul(f, m), z, 0};
    if (z.real() < 40) r = add(r, {mul(timesI(cisPi(order)), mul(f, p)), -z, 0});
    return true;
  };
  Scaled r;
  if (large(nu, r)) return r;
  Debye d;
  if (d.init(nu, z)) {
    const double f = 1 / std::sqrt(2 * kPi * nu);
    r = {mul(d.factor, d.minus) * f, d.nuEta, 0};
    if (d.twoTerms) r = add(r, {mul(mul(timesI(cisPi(nu)), d.factor), d.plus) * f, -d.nuEta, 0});
    return r;
  }
  // Forward recurrence where I does not decay with the order.
  if (az >= 18 && nu < 0.9 * az && nu * nu * z.real() < az * az) {
    const double steps = std::floor(nu), mu = nu - steps;
    Scaled s;
    if (large(mu, r) && large(mu + 1, s)) {
      s.n -= r.n;
      Cx a = r.v, b = s.value(-r.e);
      const Cx w = 2.0 / z;
      for (double k = 1; k <= steps; ++k) {
        const Cx next = a - mul(w * (mu + k), b);
        a = b;
        b = next;
      }
      return {a, r.e, r.n};
    }
  }
  // The continued fraction for I(nu+1) / I(nu), and the Wronskian with K. Ref: DLMF 10.33.1, 10.28.2.
  if (nu > 1e8) return {kNaN, 0.0, 0};  // too many steps
  const Cx w = 2.0 / z;
  const double tiny = 1e-290;
  Cx f = tiny, c = f, dd = 0.0;
  for (double k = 1; k < 1e9; ++k) {
    const Cx b = w * (nu + k);
    dd = b + dd;
    if (dd == 0.0) dd = tiny;
    c = b + 1.0 / c;
    if (c == 0.0) c = tiny;
    dd = 1.0 / dd;
    const Cx e = mul(c, dd);
    f = mul(f, e);
    if (absMax(e - 1.0) <= kEps) break;
  }
  const Pair k = kPair(nu, z);
  Scaled s = k.b;
  s.v = 1.0 / mul(z, k.b.v + mul(f, k.a.v));
  s.e = -k.b.e;
  s.n = -k.b.n;
  return s;
}

// The same for both signs of Im z.
inline Scaled kHalf(double nu, const Cx& z) {
  return std::signbit(z.imag()) ? kRight(nu, std::conj(z)).conj() : kRight(nu, z);
}
inline Scaled iHalf(double nu, const Cx& z) {
  return std::signbit(z.imag()) ? iRight(nu, std::conj(z)).conj() : iRight(nu, z);
}

enum class Kind { J, Y, I, K, H1, H2 };

struct Result {
  Cx value;
  int error = 0;  // as in AMOS: 0 normal, 2 overflow, 3 reduced accuracy, 4 no accuracy
};

inline Scaled realPart(Scaled s) {  // of a number with a complex exponent
  const Cx phase(0.0, s.e.imag());
  s.v = Scaled{s.v, phase, 0}.value().real();
  s.e = s.e.real();
  return s;
}

// J, Y, H1 and H2 of the order nu >= 0 for Im z >= 0, z != 0. Ref: DLMF 10.27.6, 10.27.8, 10.4.3.
struct Cylinder {
  Scaled j, y, h1, h2;
  Cylinder(double nu, const Cx& z, bool needJ, bool needOther) {
    const Cx r(z.imag(), -z.real());  // -i z
    if (z.imag() == 0 && z.real() > 0) {
      if (needOther || z.real() >= nu) {
        h1 = kHalf(nu, r).times(mul(Cx(0, -2 / kPi), cisPi(-nu / 2)));
        h2 = h1.conj();
        y = realPart(h1.times(Cx(0, -1)));
      }
      if (z.real() >= nu)
        j = realPart(h1);
      else if (needJ)
        j = realPart(iHalf(nu, r).times(cisPi(nu / 2)));
      return;
    }
    j = iHalf(nu, r).times(cisPi(nu / 2));
    if (!needOther) return;
    h1 = kHalf(nu, r).times(mul(Cx(0, -2 / kPi), cisPi(-nu / 2)));
    h2 = add(j.times(2.0), h1.times(-1.0));
    y = add(h1.times(Cx(0, -1)), j.times(Cx(0, 1)));
  }
};

inline Scaled jy(Kind kind, double nu, const Cx& z) {
  if (z.imag() < 0) {
    const Kind other = kind == Kind::H1 ? Kind::H2 : kind == Kind::H2 ? Kind::H1 : kind;
    return jy(other, nu, std::conj(z)).conj();
  }
  const double m = std::abs(nu);
  double s, c;
  sinCosPi(m, s, c);
  if (nu < 0) {  // Ref: DLMF 10.2.3, 10.4.6.
    if (kind == Kind::H1) return jy(kind, m, z).times(cisPi(m));
    if (kind == Kind::H2) return jy(kind, m, z).times(cisPi(-m));
    const double fj = kind == Kind::J ? c : s, fy = kind == Kind::J ? -s : c;
    if (fy == 0) return jy(Kind::J, m, z).times(fj);
    if (fj == 0) return jy(Kind::Y, m, z).times(fy);
    return add(jy(Kind::J, m, z).times(fj), jy(Kind::Y, m, z).times(fy));
  }
  if (z.imag() == 0 && z.real() < 0 && (kind == Kind::J || kind == Kind::Y)) {  // Ref: DLMF 10.11.1, 10.11.2.
    const Cylinder f(m, -z.real(), kind == Kind::J || c != 0, kind == Kind::Y);
    if (kind == Kind::J) return f.j.times(Cx(c, s));
    return add(f.y.times(Cx(c, -s)), f.j.times(Cx(0, 2 * c)));
  }
  const Cylinder f(m, z, kind != Kind::H1, kind != Kind::J);
  return kind == Kind::J ? f.j : kind == Kind::Y ? f.y : kind == Kind::H1 ? f.h1 : f.h2;
}

inline Scaled ik(Kind kind, double nu, const Cx& z) {
  const double m = std::abs(nu);
  double s, c;
  sinCosPi(m, s, c);
  if (kind == Kind::I && nu < 0 && s != 0)  // Ref: DLMF 10.27.2.
    return add(ik(Kind::I, m, z), ik(Kind::K, m, z).times(2 / kPi * s));
  const bool real = z.imag() == 0;
  auto part = [&](Kind k, const Cx& w) {
    const Scaled r = k == Kind::I ? iHalf(m, w) : kHalf(m, w);
    return real ? realPart(r) : r;
  };
  if (z.real() >= 0) return part(kind, z);
  // Ref: DLMF 10.34.1, 10.34.2.
  const double up = z.imag() < 0 ? -1 : 1;
  const Cx w = real ? Cx(-z.real()) : -z;
  if (kind == Kind::I) return part(Kind::I, w).times(Cx(c, up * s));
  return add(part(Kind::K, w).times(Cx(c, -up * s)), part(Kind::I, w).times(Cx(0, -up * kPi)));
}

// The factor that 'scaled' output has, as the exponent of e.
inline Cx scaleExponent(Kind kind, const Cx& z) {
  switch (kind) {
    case Kind::J:
    case Kind::Y:
      return -std::abs(z.imag());
    case Kind::I:
      return -std::abs(z.real());
    case Kind::K:
      return z;
    case Kind::H1:
      return {z.imag(), -z.real()};
    default:
      return {-z.imag(), z.real()};
  }
}

inline Cx atZero(Kind kind, double nu) {
  const double m = std::abs(nu);
  double s, c;
  sinCosPi(m, s, c);
  switch (kind) {
    case Kind::J:
    case Kind::I:
      if (nu == 0) return 1.0;
      if (nu > 0 || s == 0) return 0.0;
      return std::fmod(std::floor(m), 2) == 0 ? kInf : -kInf;  // the sign of 1 / Gamma(1 - m)
    case Kind::Y:
      return nu > 0 || s == 0 || c != 0 ? (nu < 0 && c < 0 ? kInf : -kInf) : 0.0;
    case Kind::K:
      return kInf;
    default:
      return {kNaN, kNaN};
  }
}

inline Result evaluate(Kind kind, double nu, const Cx& z, bool scaled) {
  if (std::isnan(nu) || std::isnan(z.real()) || std::isnan(z.imag())) return {kNaN, 0};
  if (std::isinf(nu)) return {kind == Kind::J && nu > 0 && std::isfinite(absMax(z)) ? 0.0 : kNaN, 4};
  if (z == 0.0) {
    const Cx v = atZero(kind, nu);
    return {v, std::isinf(v.real()) ? 2 : 0};
  }
  if (std::isinf(z.real()) || std::isinf(z.imag())) {
    if (z.imag() != 0) return {Cx(kNaN, kNaN), 4};
    if (kind == Kind::I && !scaled) {
      double s = 0, c = 1;
      if (z.real() < 0) sinCosPi(nu, s, c);
      return {Cx(c == 0 ? 0.0 : c * kInf, s == 0 ? 0.0 : s * kInf), 2};
    }
    if (kind == Kind::K && z.real() < 0 && !scaled) return {Cx(0, -kInf), 2};
    return {0.0, 0};
  }
  if (absMax(z) > 1e300) return {Cx(kNaN, kNaN), 4};
  const Scaled s = kind == Kind::I || kind == Kind::K ? ik(kind, nu, z) : jy(kind, nu, z);
  const Cx v = s.value(scaled ? scaleExponent(kind, z) : Cx(0.0));
  // Limits of AMOS for the reduction of large arguments and orders.
  const double big = std::max(std::abs(z), std::abs(nu));
  return {v, std::isinf(v.real()) || std::isinf(v.imag()) ? 2
             : big > 1073741823.5                         ? 4
             : big > 32767.999992370602                   ? 3
                                                          : 0};
}

// Airy functions: kind 0 is Ai, 1 is Ai', 2 is Bi, 3 is Bi'. Ref: DLMF 9.6(i), 9.6(ii).
inline Result airy(int kind, const Cx& z, bool scaled) {
  if (std::isnan(z.real()) || std::isnan(z.imag())) return {kNaN, 0};
  if (z.imag() < 0) {
    Result r = airy(kind, std::conj(z), scaled);
    r.value = std::conj(r.value);
    return r;
  }
  const bool real = z.imag() == 0, derivative = kind % 2 == 1;
  if (std::isinf(z.real()) || std::isinf(z.imag())) {
    if (!real) return {Cx(kNaN, kNaN), 4};
    if (z.real() < 0) return {derivative ? kNaN : 0.0, 0};
    if (scaled) return {kind == 0 || kind == 2 ? 0.0 : kind == 1 ? -kInf : kInf, 0};
    return {kind < 2 ? 0.0 : kInf, kind < 2 ? 0 : 2};
  }
  static constexpr double kAi0 = 0.35502805388781723926, kDAi0 = -0.25881940379280679840;
  static constexpr double kBi0 = 0.61492662744600073515, kDBi0 = 0.44828835735382635791;
  const Cx root = real && z.real() < 0 ? Cx(0, std::sqrt(-z.real())) : std::sqrt(z);
  const Cx zeta = 2.0 / 3.0 * mul(z, root);
  const Cx exponent = !scaled ? Cx(0.0) : kind < 2 ? zeta : Cx(-std::abs(zeta.real()));
  if (std::abs(z) < 1e-8) {
    const double f = kind < 2 ? kAi0 : kBi0, g = kind < 2 ? kDAi0 : kDBi0;
    return {(derivative ? g + 0.5 * f * z * z : f + g * z) * std::exp(exponent), 0};
  }
  // Beyond arg z = pi/3, zeta = zeta' exp(i pi) with zeta' in the right half-plane.
  const bool turned = z.real() < 0 || z.imag() > 1.7320508075688772 * z.real();
  const Cx w = turned ? Cx(std::max(-zeta.real(), 0.0), -zeta.imag()) : Cx(std::max(zeta.real(), 0.0), zeta.imag());
  const double nu = derivative ? 2.0 / 3.0 : 1.0 / 3.0;
  double s, c;
  sinCosPi(nu, s, c);
  Scaled k = kHalf(nu, w), i;
  if (turned || kind >= 2) i = iHalf(nu, w);
  if (real && !turned) k = realPart(k), i = realPart(i);
  if (turned) {
    k = add(k.times(Cx(c, -s)), i.times(Cx(0, -kPi)));
    i = i.times(Cx(c, s));
  }
  const double sqrt3 = 1.7320508075688772935;
  Scaled r;
  if (kind < 2)
    r = k.times(derivative ? z * (-1 / (kPi * sqrt3)) : root / (kPi * sqrt3));
  else
    r = add(i.times(2.0), k.times(2 / kPi * s)).times((derivative ? z : root) / sqrt3);
  if (real) r = realPart(r);
  const Cx v = r.value(exponent);
  const double big = std::abs(zeta);
  return {v, std::isinf(v.real()) || std::isinf(v.imag()) ? 2
             : big > 1073741823.5                         ? 4
             : big > 32767.999992370602                   ? 3
                                                          : 0};
}

}  // namespace bessel
}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_Bessel_H
