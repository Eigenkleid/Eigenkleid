// EigenKleid: polynomials in several variables with exact complex coefficients.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Polynomial_H
#define EigenKleid_Polynomial_H

#include "BigInt.h"
#include <functional>
#include <map>

namespace EigenKleid {
namespace internal {

// The steps that a calculation with polynomials may still take. A common divisor can need very many of them, and then
// the caller goes on without it.
struct PolynomialWork {
  struct Exceeded {};
  int64_t left;
  void use(size_t n) {
    pollInterrupt();
    if ((left -= int64_t(n)) < 0) throw Exceeded();
  }
};

class Polynomial {
 public:
  using Exponents = std::vector<int>;  // one for each variable
  using Coefficients = std::map<int, Polynomial, std::greater<int>>;

  Polynomial() = default;
  Polynomial(const ComplexFraction& c, size_t variables) { add(Exponents(variables), c); }

  const std::map<Exponents, ComplexFraction, std::greater<Exponents>>& terms() const { return m_terms; }
  bool isZero() const { return m_terms.empty(); }
  bool isNumber() const {
    return isZero() || (m_terms.size() == 1 && std::all_of(m_terms.begin()->first.begin(), m_terms.begin()->first.end(),
                                                           [](int n) { return n == 0; }));
  }
  bool isOne() const { return isNumber() && !isZero() && m_terms.begin()->second.isOne(); }
  size_t variables() const { return isZero() ? 0 : m_terms.begin()->first.size(); }
  void add(const Exponents& e, const ComplexFraction& c) {
    if (c.isZero()) return;
    const auto at = m_terms.emplace(e, c);
    if (at.second) return;
    at.first->second = at.first->second + c;
    if (at.first->second.isZero()) m_terms.erase(at.first);
  }
  int degree(size_t v) const {
    int d = 0;
    for (const auto& t : m_terms) d = std::max(d, t.first[v]);
    return d;
  }
  // The size of the largest number.
  size_t bits() const {
    size_t n = 0;
    for (const auto& t : m_terms)
      for (const Fraction* f : {&t.second.re, &t.second.im}) n = std::max({n, f->top.bits(), f->bottom.bits()});
    return n;
  }
  Polynomial scaled(const ComplexFraction& c) const {
    Polynomial r;
    for (const auto& t : m_terms) r.add(t.first, t.second * c);
    return r;
  }
  friend bool operator==(const Polynomial& a, const Polynomial& b) { return a.m_terms == b.m_terms; }

  static Polynomial sum(Polynomial a, const Polynomial& b, const ComplexFraction& c, PolynomialWork& w) {
    w.use(b.m_terms.size());
    for (const auto& t : b.m_terms) a.add(t.first, t.second * c);
    return a;
  }
  static Polynomial product(const Polynomial& a, const Polynomial& b, PolynomialWork& w) {
    Polynomial r;
    const size_t cost = b.m_terms.size() * (1 + (a.bits() / 32) * (b.bits() / 32) / 16);
    for (const auto& s : a.m_terms) {
      w.use(cost);
      for (const auto& t : b.m_terms) r.add(joined(s.first, t.first, 1), s.second * t.second);
    }
    return r;
  }
  static Polynomial power(const Polynomial& a, int n, PolynomialWork& w) {
    Polynomial r(1, a.variables());
    for (int k = 0; k < n; ++k) r = product(r, a, w);
    return r;
  }
  // The quotient, when b divides a.
  static bool divide(Polynomial a, const Polynomial& b, Polynomial& q, PolynomialWork& w) {
    q = Polynomial();
    const auto& first = *b.m_terms.begin();
    while (!a.isZero()) {
      const Exponents e = joined(a.m_terms.begin()->first, first.first, -1);
      if (std::any_of(e.begin(), e.end(), [](int n) { return n < 0; })) return false;
      const ComplexFraction c = a.m_terms.begin()->second / first.second;
      q.add(e, c);
      w.use(b.m_terms.size());
      for (const auto& t : b.m_terms) a.add(joined(e, t.first, 1), -(c * t.second));
    }
    return true;
  }
  static Polynomial quotient(const Polynomial& a, const Polynomial& b, PolynomialWork& w) {
    Polynomial q;
    return b.isOne() || !divide(a, b, q, w) ? a : q;
  }
  // As a polynomial in the variable v.
  Coefficients in(size_t v) const {
    Coefficients r;
    for (const auto& t : m_terms) {
      Exponents e = t.first;
      const int n = std::exchange(e[v], 0);
      r[n].add(e, t.second);
    }
    return r;
  }
  // The multiple whose coefficients are whole numbers without a common divisor, the first with a positive real part.
  Polynomial normal() const {
    if (isZero()) return *this;
    BigInt bottom(1);
    for (const auto& t : m_terms)
      for (const Fraction* f : {&t.second.re, &t.second.im})
        bottom = bottom / BigInt::gcd(bottom, f->bottom) * f->bottom;
    ComplexFraction g;
    if (std::all_of(m_terms.begin(), m_terms.end(), [](const auto& t) { return t.second.isReal(); })) {
      BigInt top;
      for (const auto& t : m_terms) {
        top = BigInt::gcd(top, t.second.re.top * (bottom / t.second.re.bottom));
        if (top.isOne()) break;
      }
      g = Fraction(top);
    } else {
      for (const auto& t : m_terms) g = ComplexFraction::gcd(g, t.second * ComplexFraction(Fraction(bottom)));
    }
    ComplexFraction c = ComplexFraction(Fraction(bottom)) / g;
    const ComplexFraction first = m_terms.begin()->second * c;
    for (int k = 0; k < 4; ++k)
      if (const ComplexFraction f = first * turn(k); f.re.sign() > 0 && f.im.sign() >= 0) return scaled(c * turn(k));
    return scaled(c);
  }

  // The greatest common divisor, up to a number, by algorithm C with the primitive remainder sequence; variables that
  // it cannot have are found from an image first. Ref: Brown, J. ACM 18 (1971) 478, sections 2.4, 3.3 and 4.1.
  // https://doi.org/10.1145/321662.321664
  static Polynomial gcd(const Polynomial& a, const Polynomial& b, PolynomialWork& w) {
    if (a.isZero()) return b.normal();
    if (b.isZero()) return a.normal();
    const size_t n = a.variables();
    const Polynomial one(1, n);
    if (a.isNumber() || b.isNumber()) return one;
    size_t main = n;
    int least = 0, expected = 0;
    for (size_t v = 0; v < n; ++v) {
      const int p = a.degree(v), q = b.degree(v);
      if (p == 0 && q == 0) continue;
      const int d = p == 0 || q == 0 ? 0 : imageDegree(a, b, v, w);
      if (d == 0) {
        // The divisor does not have v, so that it divides each coefficient.
        Polynomial g;
        for (const Polynomial* x : {&a, &b})
          for (const auto& c : x->in(v)) {
            g = gcd(g, c.second, w);
            if (g.isNumber()) return one;
          }
        return g;
      }
      // Few steps lead from the smaller degree to that of the divisor.
      const int steps = std::min(p, q) - std::max(d, 0);
      if (main == n || steps < least) main = v, least = steps, expected = d;
    }
    Polynomial s = a, t = b;
    const Polynomial c = gcd(primitive(s, main, w), primitive(t, main, w), w);
    if (s.degree(main) < t.degree(main)) std::swap(s, t);
    while (true) {
      if (t.degree(main) == expected) {
        // The image shows that the divisor has no larger degree, so that t is the divisor when it divides both.
        Polynomial p, q;
        const Polynomial d = product(c, t, w).normal();
        if (divide(a, d, p, w) && divide(b, d, q, w)) return d;
      }
      Polynomial r = remainder(s, t, main, w);
      if (r.isZero()) return product(c, t, w).normal();
      if (r.degree(main) == 0) return c;
      primitive(r, main, w);
      s = std::exchange(t, std::move(r));
    }
  }

 private:
  static ComplexFraction turn(int k) {
    return k == 0 ? ComplexFraction(1) : k == 1 ? ComplexFraction(-1) : ComplexFraction(0, k == 2 ? 1 : -1);
  }
  static Exponents joined(Exponents a, const Exponents& b, int sign) {
    for (size_t k = 0; k < a.size(); ++k) a[k] += sign * b[k];
    return a;
  }
  // Divides p by the common divisor of its coefficients as a polynomial in v, and returns that divisor.
  static Polynomial primitive(Polynomial& p, size_t v, PolynomialWork& w) {
    Polynomial g;
    for (const auto& c : p.in(v)) {
      g = gcd(g, c.second, w);
      if (g.isNumber()) break;
    }
    const size_t words = p.bits() / 32;
    w.use(p.m_terms.size() * (1 + words * words / 4));
    p = quotient(p, g, w).normal();
    return g;
  }
  // The pseudo-remainder of a and b as polynomials in v. Ref: Brown (1971), section 2.3.
  static Polynomial remainder(Polynomial a, const Polynomial& b, size_t v, PolynomialWork& w) {
    const int d = b.degree(v);
    const Polynomial first = b.in(v).begin()->second;
    while (!a.isZero() && a.degree(v) >= d) {
      const int n = a.degree(v);
      const Polynomial top = a.in(v).begin()->second;
      Polynomial shifted;
      for (const auto& t : b.m_terms) {
        Exponents e = t.first;
        e[v] += n - d;
        shifted.add(e, t.second);
      }
      a = sum(product(a, first, w), product(shifted, top, w), -1, w);
    }
    return a;
  }

  // ---- images with whole numbers modulo a prime ----

  static constexpr uint64_t Prime = 2013265921;  // 15 * 2^27 + 1, which has a square root of -1
  static uint64_t powerOf(uint64_t a, uint64_t n) {
    uint64_t r = 1;
    for (; n; n >>= 1, a = a * a % Prime)
      if (n & 1) r = r * a % Prime;
    return r;
  }
  static bool image(const Fraction& f, uint64_t& r) {
    const auto of = [](const BigInt& n) {
      int64_t m = 0;
      (n % BigInt(int64_t(Prime))).small(m);
      return uint64_t(m < 0 ? m + int64_t(Prime) : m);
    };
    const uint64_t d = of(f.bottom);
    r = of(f.top) * powerOf(d, Prime - 2) % Prime;
    return d != 0;
  }
  // The image as a polynomial in v, with numbers for the other variables; false when its degree is smaller.
  static bool image(const Polynomial& p, size_t v, std::vector<uint64_t>& r) {
    static const uint64_t unit = powerOf(31, (Prime - 1) / 4);  // its square is -1
    r.assign(size_t(p.degree(v)) + 1, 0);
    for (const auto& t : p.m_terms) {
      uint64_t c = 0, i = 0;
      if (!image(t.second.re, c) || !image(t.second.im, i)) return false;
      c = (c + i * unit) % Prime;
      for (size_t k = 0; k < t.first.size(); ++k)
        if (k != v && t.first[k])
          c = c * powerOf((1000003 * (k + 1) + 7919 * k * k) % Prime, uint64_t(t.first[k])) % Prime;
      uint64_t& at = r[size_t(t.first[v])];
      at = (at + c) % Prime;
    }
    return r.back() != 0;
  }
  // The degree in v of the common divisor of the images, which that of the common divisor cannot exceed, or -1.
  static int imageDegree(const Polynomial& a, const Polynomial& b, size_t v, PolynomialWork& w) {
    std::vector<uint64_t> p, q;
    w.use(a.m_terms.size() + b.m_terms.size());
    if (!image(a, v, p) || !image(b, v, q)) return -1;
    while (q.size() > 1) {
      const uint64_t inverse = powerOf(q.back(), Prime - 2);
      w.use(p.size());
      while (p.size() >= q.size()) {
        const uint64_t c = p.back() * inverse % Prime;
        const size_t from = p.size() - q.size();
        for (size_t k = 0; k < q.size(); ++k) p[from + k] = (p[from + k] + (Prime - c) * q[k]) % Prime;
        while (!p.empty() && p.back() == 0) p.pop_back();
      }
      std::swap(p, q);
      if (q.empty()) return int(p.size()) - 1;
    }
    return 0;
  }

  std::map<Exponents, ComplexFraction, std::greater<Exponents>> m_terms;
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_Polynomial_H
