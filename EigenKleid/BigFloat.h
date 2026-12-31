// EigenKleid: real and complex numbers with a chosen number of bits, and their elementary functions.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_BigFloat_H
#define EigenKleid_BigFloat_H

#include "BigInt.h"
#include <complex>

namespace EigenKleid {
namespace internal {

// m * 2^e
struct BigFloat {
  BigInt m;
  int64_t e = 0;

  BigFloat() = default;
  BigFloat(int64_t v) : m(v) {}  // NOLINT: numbers convert
  BigFloat(BigInt a, int64_t b) : m(std::move(a)), e(b) {}
  bool isZero() const { return m.isZero(); }
  int sign() const { return m.sign(); }
  BigFloat operator-() const { return {-m, e}; }
  BigFloat abs() const { return {m.abs(), e}; }
  // The number is below 2^size() and not below 2^(size() - 1).
  int64_t size() const { return isZero() ? std::numeric_limits<int64_t>::min() / 4 : int64_t(m.bits()) + e; }
  BigFloat scaled(int64_t n) const { return {m, e + n}; }  // times 2^n
  double value() const {
    if (isZero()) return 0;
    const int64_t drop = int64_t(m.bits()) - 60;
    int64_t top = 0;
    (drop > 0 ? shifted(m, -drop) : m).small(top);
    const int64_t n = std::min<int64_t>(std::max<int64_t>(e + std::max<int64_t>(drop, 0), -100000), 100000);
    return std::ldexp(double(top), int(n));
  }
  Fraction fraction() const { return e < 0 ? Fraction(m, BigInt(1) << size_t(-e)) : Fraction(m << size_t(e)); }
  static BigInt shifted(const BigInt& a, int64_t n) { return n < 0 ? a >> size_t(-n) : a << size_t(n); }
};

// The operations with a relative error of about 2^-bits. Ref: Brent, Analytic Computational Complexity (1976) 151.
// https://doi.org/10.1016/b978-0-12-697560-4.50014-9
class BigMath {
 public:
  explicit BigMath(size_t bits) : m_bits(int64_t(bits)) {}

  size_t bits() const { return size_t(m_bits); }
  BigFloat rounded(BigFloat a) const {
    const int64_t drop = int64_t(a.m.bits()) - m_bits;
    if (drop <= 0) return a;
    const bool negative = a.m.sign() < 0;
    const BigInt top = BigFloat::shifted(a.m.abs() + (BigInt(1) << size_t(drop - 1)), -drop);
    return {negative ? -top : top, a.e + drop};
  }
  BigFloat from(const Fraction& f) const {
    if (f.isInteger()) return rounded({f.top, 0});
    const int64_t n = std::max<int64_t>(m_bits + 2 + int64_t(f.bottom.bits()) - int64_t(f.top.bits()), 0);
    return rounded({(f.top << size_t(n)) / f.bottom, -n});
  }
  BigFloat add(const BigFloat& a, const BigFloat& b) const {
    if (a.isZero()) return rounded(b);
    if (b.isZero()) return rounded(a);
    if (a.size() > b.size() + m_bits + 2) return rounded(a);
    if (b.size() > a.size() + m_bits + 2) return rounded(b);
    const int64_t e = std::min(a.e, b.e);
    return rounded({(a.m << size_t(a.e - e)) + (b.m << size_t(b.e - e)), e});
  }
  BigFloat sub(const BigFloat& a, const BigFloat& b) const { return add(a, -b); }
  BigFloat mul(const BigFloat& a, const BigFloat& b) const { return rounded({a.m * b.m, a.e + b.e}); }
  BigFloat div(const BigFloat& a, const BigFloat& b) const {
    const int64_t n = std::max<int64_t>(m_bits + 2 + int64_t(b.m.bits()) - int64_t(a.m.bits()), 0);
    return rounded({(a.m << size_t(n)) / b.m, a.e - b.e - n});
  }
  BigFloat sqrt(const BigFloat& a) const {
    if (a.isZero()) return a;
    int64_t n = std::max<int64_t>(2 * m_bits + 4 - int64_t(a.m.bits()), 0);
    if ((a.e - n) % 2) ++n;
    return rounded({BigInt::root(a.m << size_t(n), 2), (a.e - n) / 2});
  }
  BigFloat pi() const {
    const size_t n = size_t(m_bits) + 8;
    return rounded({BigInt::scaledPi(n), -int64_t(n)});
  }
  // log(x) = log(x * 2^n) - n * log(2), where x * 2^n is so large that pi / (2 * a) is its logarithm, with the
  // arithmetic-geometric mean a of 1 and 4 / (x * 2^n). Ref: Brent (1976), section 9.
  BigFloat log(const BigFloat& x) const {
    // Near 1, the leading digits go away.
    const BigFloat d = sub(x, 1);
    if (d.isZero()) return 0;
    const int64_t lost = std::max<int64_t>(-d.size(), 0);
    if (lost > m_bits) return sub(d, mul(d, d).scaled(-1));
    const BigMath more(size_t(m_bits + lost + 24 + int64_t(std::log2(double(m_bits)) + 1)));
    const int64_t n = more.m_bits / 2 + 4 - x.size();
    const BigFloat two = more.logOfLarge({BigInt(1), more.m_bits / 2 + 4}), all = more.logOfLarge(x.scaled(n));
    return rounded(more.sub(all, more.div(more.mul(n, two), more.m_bits / 2 + 4)));
  }
  // The power series for x / 2^k, squared k times.
  BigFloat exp(const BigFloat& x) const {
    if (x.isZero()) return 1;
    if (x.size() > 40) throw Error("The exponent is too large", SourceLoc(), "EigenKleid:symbolic:tooLarge");
    const int64_t root = int64_t(std::sqrt(double(m_bits))) + 1, k = std::max<int64_t>(root + x.size(), 0);
    const BigMath more(size_t(m_bits + k + 16));
    const BigFloat y = x.scaled(-k);
    BigFloat s = 1, term = 1;
    for (int64_t n = 1; !term.isZero() && term.size() > s.size() - more.m_bits; ++n) {
      term = more.div(more.mul(term, y), n);
      s = more.add(s, term);
    }
    for (int64_t n = 0; n < k; ++n) s = more.mul(s, s);
    return rounded(s);
  }
  // sin(x) and cos(x), by the power series of the sine for the rest of x and pi / 2, divided by 2^k.
  void sincos(const BigFloat& x, BigFloat& s, BigFloat& c) const {
    const int64_t large = std::max<int64_t>(x.size(), 0);
    if (large > 100000) throw Error("The angle is too large", SourceLoc(), "EigenKleid:symbolic:tooLarge");
    const int64_t k = int64_t(std::sqrt(double(m_bits))) / 2 + 1;
    BigMath more(size_t(m_bits + large + 2 * k + 24));
    // Close to a multiple of pi / 2, the leading digits of the rest go away.
    BigFloat rest;
    int64_t turns = 0;
    for (int again = 0;; ++again) {
      const BigFloat half = more.pi().scaled(-1), q = more.div(x, half);
      BigInt n = BigFloat::shifted(q.m.abs(), q.e);  // rounded towards 0
      const BigInt twice = BigFloat::shifted(q.m.abs(), q.e + 1);
      if (twice.isOdd()) n = n + BigInt(1);
      if (q.sign() < 0) n = -n;
      rest = more.sub(x, more.mul({n, 0}, half));
      (((n % BigInt(4)) + BigInt(4)) % BigInt(4)).small(turns);
      const int64_t lost = std::max<int64_t>(-rest.size(), 0);
      if (rest.isZero() || lost < 2 * k || again) break;
      more = BigMath(size_t(more.m_bits + lost));
    }
    const BigFloat y = rest.scaled(-k), square = more.mul(y, y);
    // 1 - cos(y), so that no digits go away when the angle is doubled: 1 - cos(2 * y) = 2 * t * (2 - t).
    BigFloat t = 0, term = 1;
    for (int64_t n = 1; !term.isZero(); ++n) {
      term = more.div(more.mul(term, square), 2 * n * (2 * n - 1));
      t = n % 2 ? more.add(t, term) : more.sub(t, term);
      if (term.size() < t.size() - more.m_bits) break;
    }
    for (int64_t n = 0; n < k; ++n) t = more.mul(t, more.sub(2, t)).scaled(1);
    const BigFloat cosine = more.sub(1, t);
    BigFloat sine = more.sqrt(more.mul(t, more.sub(2, t)));
    if (rest.sign() < 0) sine = -sine;
    s = rounded(turns == 0 ? sine : turns == 1 ? cosine : turns == 2 ? -sine : -cosine);
    c = rounded(turns == 0 ? cosine : turns == 1 ? -sine : turns == 2 ? -cosine : sine);
  }
  // The angle of (x, y). With an angle a near it, y * cos(a) - x * sin(a) is the sine of the error.
  BigFloat atan2(const BigFloat& y, const BigFloat& x) const {
    if (y.isZero()) return x.sign() < 0 ? pi() : BigFloat(0);
    // A small angle keeps its relative error.
    const int64_t lost = x.sign() > 0 ? std::max<int64_t>(x.size() - y.size(), 0) : 0;
    const BigMath more(size_t(m_bits + 24));
    const BigFloat r = more.sqrt(more.add(more.mul(x, x), more.mul(y, y)));
    const BigFloat u = more.div(x, r), v = more.div(y, r);
    if (lost > m_bits) return rounded(more.div(y, x));
    const double start = lost > 40 ? 0 : std::atan2(v.value(), u.value());
    BigFloat a = more.from(Fraction::exact(start));
    for (int k = 0; k < 64; ++k) {
      BigFloat s, c;
      more.sincos(a, s, c);
      const BigFloat d = more.sub(more.mul(v, c), more.mul(u, s));
      a = more.add(a, d);
      if (d.isZero() || 3 * d.size() < std::min<int64_t>(a.size(), 0) - m_bits - 4) break;
    }
    return rounded(a);
  }

 private:
  BigFloat logOfLarge(const BigFloat& y) const {
    BigFloat a = 1, b = div(4, y);
    while (true) {
      const BigFloat d = sub(a, b);
      if (d.isZero() || d.size() < a.size() - m_bits / 2 - 2) break;
      const BigFloat next = add(a, b).scaled(-1);
      b = sqrt(mul(a, b));
      a = next;
    }
    return div(pi(), add(a, b));
  }

  int64_t m_bits;
};

// Complex numbers; a part that is exactly 0 stays so.
struct BigComplex {
  BigFloat re, im;
  bool isReal() const { return im.isZero(); }
  BigComplex operator-() const { return {-re, -im}; }
};

class BigComplexMath {
 public:
  using C = BigComplex;
  explicit BigComplexMath(size_t bits) : r(bits) {}
  const BigMath r;

  C add(const C& a, const C& b) const { return {r.add(a.re, b.re), r.add(a.im, b.im)}; }
  C sub(const C& a, const C& b) const { return add(a, -b); }
  C mul(const C& a, const C& b) const {
    return {r.sub(r.mul(a.re, b.re), r.mul(a.im, b.im)), r.add(r.mul(a.re, b.im), r.mul(a.im, b.re))};
  }
  BigFloat size(const C& a) const {
    return a.isReal() ? a.re.abs() : r.sqrt(r.add(r.mul(a.re, a.re), r.mul(a.im, a.im)));
  }
  C div(const C& a, const C& b) const {
    if (b.isReal()) return {r.div(a.re, b.re), r.div(a.im, b.re)};
    const BigFloat n = r.add(r.mul(b.re, b.re), r.mul(b.im, b.im));
    const C p = mul(a, {b.re, -b.im});
    return {r.div(p.re, n), r.div(p.im, n)};
  }
  C sqrt(const C& a) const {
    if (a.isReal()) return a.re.sign() < 0 ? C{0, r.sqrt(-a.re)} : C{r.sqrt(a.re), 0};
    // The larger part first, and the other one from 2 * re * im.
    const BigFloat s = r.sqrt(r.add(size(a), a.re.abs()).scaled(-1)), t = r.div(a.im.abs().scaled(-1), s);
    const bool below = a.im.sign() < 0;
    if (a.re.sign() < 0) return {t, below ? -s : s};
    return {s, below ? -t : t};
  }
  C exp(const C& a) const {
    const BigFloat e = r.exp(a.re);
    if (a.isReal()) return {e, 0};
    BigFloat s, c;
    r.sincos(a.im, s, c);
    return {r.mul(e, c), r.mul(e, s)};
  }
  C log(const C& a) const {
    if (a.isReal() && a.re.sign() > 0) return {r.log(a.re), 0};
    return {r.log(size(a)), r.atan2(a.im, a.re)};
  }
  // sinh and cosh; a small number keeps its relative error by the caller's second try with more bits.
  C sinh(const C& a) const { return half(sub(exp(a), exp(-a))); }
  C cosh(const C& a) const { return half(add(exp(a), exp(-a))); }
  C sin(const C& a) const {
    if (!a.isReal()) return turn(sinh(turn(a, 1)), -1);
    C v;
    BigFloat c;
    r.sincos(a.re, v.re, c);
    return v;
  }
  C cos(const C& a) const {
    if (!a.isReal()) return cosh(turn(a, 1));
    C v;
    BigFloat s;
    r.sincos(a.re, s, v.re);
    return v;
  }
  C atan(const C& a) const {
    if (a.isReal()) return {r.atan2(a.re, 1), 0};
    const C i = turn(a, 1);
    return half(turn(sub(log(sub({1, 0}, i)), log(add({1, 0}, i))), 1));
  }
  C asin(const C& a) const {
    if (a.isReal() && r.sub(1, a.re.abs()).sign() >= 0) return {r.atan2(a.re, root(a).re), 0};
    return turn(log(add(turn(a, 1), root(a))), -1);
  }
  C acos(const C& a) const {
    if (a.isReal() && r.sub(1, a.re.abs()).sign() >= 0) return {r.atan2(root(a).re, a.re), 0};
    return sub({r.pi().scaled(-1), 0}, asin(a));
  }
  C asinh(const C& a) const {
    // For a negative number, the sum would lose its digits.
    if (a.re.sign() < 0) return -asinh(-a);
    return log(add(a, sqrt(add(mul(a, a), {1, 0}))));
  }
  C acosh(const C& a) const { return log(add(a, mul(sqrt(sub(a, {1, 0})), sqrt(add(a, {1, 0}))))); }
  C atanh(const C& a) const {
    const C v = half(sub(log(add({1, 0}, a)), log(sub({1, 0}, a))));
    return a.isReal() && r.sub(a.re, 1).sign() > 0 ? C{v.re, -v.im} : v;  // the side of the cut of the usual function
  }
  // pi / (2 * M), with the arithmetic-geometric mean M of 1 and sqrt(1 - m). Ref: Brent (1976), section 7.
  C ellipticK(const C& m) const {
    if (!m.isReal() || r.sub(1, m.re).sign() <= 0) return {0, 0};
    BigFloat a = 1, b = r.sqrt(r.sub(1, m.re));
    for (int k = 0; k < 64 && !r.sub(a, b).isZero(); ++k) {
      const BigFloat next = r.add(a, b).scaled(-1);
      b = r.sqrt(r.mul(a, b));
      a = next;
    }
    return {r.div(r.pi(), a.scaled(1)), 0};
  }

 private:
  static C half(const C& a) { return {a.re.scaled(-1), a.im.scaled(-1)}; }
  static C turn(const C& a, int sign) { return sign > 0 ? C{-a.im, a.re} : C{a.im, -a.re}; }  // times i or -i
  C root(const C& a) const { return sqrt(mul(sub({1, 0}, a), add({1, 0}, a))); }              // sqrt(1 - a^2)
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_BigFloat_H
