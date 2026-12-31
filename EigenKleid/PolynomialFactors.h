// EigenKleid: the factors of polynomials with rational coefficients.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_PolynomialFactors_H
#define EigenKleid_PolynomialFactors_H

#include "Polynomial.h"
#include <random>

namespace EigenKleid {
namespace internal {

// Factors over the rational numbers. The Zassenhaus algorithm factors a polynomial in one variable modulo a prime,
// lifts the factors to a power of the prime that is larger than the numbers of true factors can be, and joins them.
class PolynomialFactors {
 public:
  using List = std::vector<std::pair<Polynomial, int>>;  // the factors with their exponents

  // The factors that cannot be divided further of p; with complex coefficients, only those without a square. They have
  // whole numbers without a
  // common divisor, so that their product is p up to a number.
  static List of(const Polynomial& p, PolynomialWork& w) {
    List r;
    if (p.isNumber()) return r;
    const size_t n = p.variables();
    // A factor without the variable v divides each coefficient.
    size_t main = n;
    for (size_t v = 0; v < n && main == n; ++v)
      if (p.degree(v) > 0) main = v;
    Polynomial content;
    for (const auto& c : p.in(main)) content = Polynomial::gcd(content, c.second, w);
    if (!content.isNumber()) {
      r = of(content, w);
      merge(r, of(Polynomial::quotient(p, content, w), w));
      return r;
    }
    for (const auto& s : withoutSquares(p.normal(), main, w))
      for (const Polynomial& f : squarefree(s.first, w)) r.emplace_back(f, s.second);
    return r;
  }

  // The parts of p with their exponents, where each part has no square, for p without a factor that lacks v:
  // Ref: Kluners (see below), section 2: the multiple factors divide p and its derivative.
  static List withoutSquares(const Polynomial& p, size_t v, PolynomialWork& w) {
    List r;
    Polynomial c = Polynomial::gcd(p, derivative(p, v), w), left = Polynomial::quotient(p.normal(), c, w);
    for (int k = 1; !left.isNumber(); ++k) {
      const Polynomial y = Polynomial::gcd(left, c, w), own = Polynomial::quotient(left, y, w).normal();
      if (!own.isNumber()) r.emplace_back(own, k);
      left = y;
      c = Polynomial::quotient(c, y, w);
    }
    return r;
  }
  static Polynomial derivative(const Polynomial& p, size_t v) {
    Polynomial r;
    for (const auto& t : p.terms())
      if (t.first[v]) {
        Polynomial::Exponents e = t.first;
        --e[v];
        r.add(e, t.second * ComplexFraction(t.first[v]));
      }
    return r;
  }

 private:
  using Whole = std::vector<BigInt>;       // the coefficients of 1, x, x^2, ...
  using Residues = std::vector<uint64_t>;  // the same modulo the prime

  static void merge(List& a, const List& b) {
    for (const auto& x : b) {
      const auto at = std::find_if(a.begin(), a.end(), [&](const auto& y) { return y.first == x.first; });
      if (at == a.end())
        a.push_back(x);
      else
        at->second += x.second;
    }
  }

  // ---- several variables ----

  // The factors of a polynomial without squares and with whole numbers. With x^(d1), x^(d1 * d2), ... for the other
  // variables, where the d are larger than the degrees, it has one variable, and its factors are products of factors
  // of that one (Kronecker).
  static std::vector<Polynomial> squarefree(const Polynomial& given, PolynomialWork& w) {
    const size_t n = given.variables();
    for (const auto& t : given.terms())
      if (!t.second.isReal()) return {given};
    // With several variables, p(0) must not be 0: else the image has powers of x as factors, which fit to many sets.
    Polynomial p = given;
    std::vector<int> shift(n);
    std::mt19937 random(5);
    const auto single = [&] {
      size_t used = 0;
      for (size_t v = 0; v < n; ++v) used += given.degree(v) > 0;
      return used == 1;
    };
    if (!single())
      for (int k = 1; !p.terms().count(Polynomial::Exponents(n)); ++k) {
        for (int& s : shift) s = int(random() % unsigned(2 * k + 1)) - k;
        p = moved(given, shift, w);
      }
    std::vector<size_t> own;
    std::vector<int64_t> step;
    int64_t size = 1;
    for (size_t v = 0; v < n; ++v)
      if (const int d = p.degree(v)) {
        own.push_back(v);
        step.push_back(size);
        size *= d + 1;
        if (size > 400) throw PolynomialWork::Exceeded();
      }
    const auto image = [&](const Polynomial& q) {
      Whole r(static_cast<size_t>(size));
      for (const auto& t : q.terms()) {
        int64_t k = 0;
        for (size_t j = 0; j < own.size(); ++j) k += step[j] * t.first[own[j]];
        r[size_t(k)] = t.second.re.top;
      }
      trim(r);
      return r;
    };
    const auto original = [&](const Whole& q) {
      Polynomial r;
      for (size_t k = 0; k < q.size(); ++k) {
        Polynomial::Exponents e(n);
        int64_t left = int64_t(k);
        for (size_t j = own.size(); j-- > 0;) e[own[j]] = int(left / step[j]), left %= step[j];
        r.add(e, ComplexFraction(Fraction(q[k])));
      }
      return r;
    };
    if (own.size() == 1) {
      std::vector<Polynomial> r;
      for (const Whole& f : factors(image(p), w)) r.push_back(original(f));
      return r;
    }
    // The image can have squares.
    std::vector<Whole> parts;
    const Whole q = image(p);
    Polynomial line;
    for (size_t k = 0; k < q.size(); ++k) line.add({int(k)}, ComplexFraction(Fraction(q[k])));
    if (!line.isNumber())
      for (const auto& s : withoutSquares(line, 0, w)) {
        Whole f(size_t(s.first.degree(0)) + 1);
        for (const auto& t : s.first.terms()) f[size_t(t.first[0])] = t.second.re.top;
        for (const Whole& g : factors(f, w))
          for (int k = 0; k < s.second; ++k) parts.push_back(g);
      }
    Polynomial rest = p;
    std::vector<Polynomial> r;
    BigInt last = q[0], first = q.back();
    join(parts, w, [&](const std::vector<size_t>& chosen) {
      // The first and last numbers are a quick check.
      BigInt a(1), b(1);
      for (const size_t k : chosen) a = a * parts[k][0], b = b * parts[k].back();
      if (!(last % a).isZero() || !(first % b).isZero()) return false;
      Whole f{BigInt(1)};
      for (const size_t k : chosen) {
        w.use(f.size() * parts[k].size());
        f = times(f, parts[k]);
      }
      const Polynomial g = original(f);
      for (size_t j = 0; j < own.size(); ++j)
        if (g.degree(own[j]) > rest.degree(own[j])) return false;
      Polynomial next;
      w.use(rest.terms().size());
      if (g.isNumber() || !Polynomial::divide(rest, g, next, w)) return false;
      r.push_back(g.normal());
      rest = next;
      last = last / a, first = first / b;
      return true;
    });
    if (!rest.isNumber()) r.push_back(rest.normal());
    for (int& s : shift) s = -s;
    for (Polynomial& f : r) f = moved(f, shift, w).normal();
    return r;
  }
  // p(x + s1, y + s2, ...)
  static Polynomial moved(const Polynomial& p, const std::vector<int>& s, PolynomialWork& w) {
    const size_t n = p.variables();
    Polynomial r;
    for (const auto& t : p.terms()) {
      Polynomial f(t.second, n);
      for (size_t v = 0; v < n; ++v) {
        if (t.first[v] == 0) continue;
        Polynomial x(ComplexFraction(s[v]), n);
        Polynomial::Exponents e(n);
        e[v] = 1;
        x.add(e, 1);
        f = Polynomial::product(f, Polynomial::power(x, t.first[v], w), w);
      }
      r = Polynomial::sum(r, f, 1, w);
    }
    return r;
  }
  // Offers sets of the parts, small ones first. A set that is taken goes away; the parts that are left at the end
  // belong to one factor.
  template <typename T, typename F>
  static void join(std::vector<T>& parts, PolynomialWork& w, const F& take) {
    for (size_t size = 1; 2 * size <= parts.size();) {
      std::vector<size_t> at(size);
      for (size_t k = 0; k < size; ++k) at[k] = k;
      bool taken = false;
      while (true) {
        w.use(1);
        if (take(at)) {
          for (size_t k = size; k-- > 0;) parts.erase(parts.begin() + std::ptrdiff_t(at[k]));
          taken = true;
          break;
        }
        size_t k = size;
        while (k > 0 && at[k - 1] == parts.size() - size + k - 1) --k;
        if (k == 0) break;
        ++at[k - 1];
        for (; k < size; ++k) at[k] = at[k - 1] + 1;
      }
      if (!taken) ++size;
    }
  }

  // ---- one variable, whole numbers ----

  static void trim(Whole& p) {
    while (!p.empty() && p.back().isZero()) p.pop_back();
  }
  static Whole times(const Whole& a, const Whole& b) {
    Whole r(a.size() + b.size() - 1);
    for (size_t i = 0; i < a.size(); ++i)
      if (!a[i].isZero())
        for (size_t j = 0; j < b.size(); ++j) r[i + j] = r[i + j] + a[i] * b[j];
    return r;
  }
  static bool divide(Whole a, const Whole& b, Whole& q) {
    q.assign(a.size() < b.size() ? 0 : a.size() - b.size() + 1, BigInt(0));
    while (a.size() >= b.size()) {
      BigInt c, left;
      BigInt::divide(a.back(), b.back(), c, left);
      if (!left.isZero()) return false;
      const size_t from = a.size() - b.size();
      q[from] = c;
      for (size_t k = 0; k < b.size(); ++k) a[from + k] = a[from + k] - c * b[k];
      trim(a);
    }
    return a.empty();
  }
  static Whole primitive(Whole p) {
    BigInt g(0);
    for (const BigInt& c : p) g = BigInt::gcd(g, c);
    if (p.back().sign() < 0) g = -g;
    for (BigInt& c : p) c = c / g;
    return p;
  }

  // The factors of f, which has no square and no common divisor of its numbers.
  // Ref: Kluners, The van Hoeij Algorithm for Factoring Polynomials, in: The LLL Algorithm (2009) 283, section 2, for
  // the steps and the bound; Collins & Encarnacion, J. Symb. Comput. 21 (1996) 313, for the choice of the prime
  // (section 2.2).
  // https://doi.org/10.1007/978-3-642-02295-1_8 https://doi.org/10.1006/jsco.1996.0014
  static std::vector<Whole> factors(Whole f, PolynomialWork& w) {
    std::vector<Whole> r;
    f = primitive(std::move(f));
    if (f.size() <= 2) return {f};
    if (f[0].isZero()) {
      f.erase(f.begin());
      r = factors(f, w);
      r.insert(r.begin(), Whole{BigInt(0), BigInt(1)});
      return r;
    }
    // Of five primes that keep the degree and give no squares, the one with the fewest factors.
    uint64_t prime = 0;
    std::vector<Residues> local;
    int good = 0;
    for (uint64_t p = 1000000007; good < 5; p += 2) {
      w.use(f.size());
      if (!isPrime(p)) continue;
      const Modulus m{p};
      const Residues g = m.from(f);
      if (g.size() != f.size() || m.gcd(g, m.derivative(g)).size() != 1) continue;
      ++good;
      std::vector<Residues> own = m.factors(m.monic(g), w);
      if (good == 1 || own.size() < local.size()) local = std::move(own), prime = p;
      if (local.size() == 1) return {f};
    }
    // |b| <= 2^n * |f| for each number b of a factor (Landau & Mignotte), here times the first number of f.
    BigInt square(0);
    for (const BigInt& c : f) square = square + c * c;
    const BigInt first = f.back().abs(), bound = ((BigInt::root(square, 2) + BigInt(1)) * first) << (f.size() + 1);
    BigInt power;
    std::vector<Whole> lifted = lift(f, local, prime, bound, power, w);
    const auto centered = [&](Whole p) {
      const BigInt half = power / BigInt(2);
      for (BigInt& c : p) {
        c = c % power;
        if (c.sign() < 0) c = c + power;
        if (c > half) c = c - power;
      }
      return p;
    };
    Whole rest = f;
    join(lifted, w, [&](const std::vector<size_t>& chosen) {
      // The number without x is a quick check.
      BigInt last = rest.back();
      for (const size_t k : chosen) last = last * lifted[k][0] % power;
      last = centered({last})[0];
      if (last.isZero() || !(rest.back() * rest[0] % last).isZero()) return false;
      Whole g{rest.back()};
      for (const size_t k : chosen) g = centered(times(g, lifted[k]));
      w.use(g.size() * rest.size());
      Whole next;
      g = primitive(std::move(g));
      if (!divide(rest, g, next)) return false;
      r.push_back(g);
      rest = next;
      return true;
    });
    if (rest.size() > 1) r.push_back(primitive(rest));
    return r;
  }
  static bool isPrime(uint64_t p) {
    for (uint64_t d = 3; d * d <= p; d += 2)
      if (p % d == 0) return false;
    return p % 2 == 1;
  }

  // Polynomials modulo a prime below 2^30.
  struct Modulus {
    uint64_t p;

    // Adds a * b to a sum that stays below 8 * p^2, so that only the end needs a division.
    void add(uint64_t& sum, uint64_t a, uint64_t b) const {
      const uint64_t most = 8 * p * p;
      sum += a * b;
      if (sum >= most) sum -= most;
    }

    uint64_t power(uint64_t a, uint64_t n) const {
      uint64_t r = 1;
      for (; n; n >>= 1, a = a * a % p)
        if (n & 1) r = r * a % p;
      return r;
    }
    uint64_t inverse(uint64_t a) const { return power(a, p - 2); }
    static void trim(Residues& a) {
      while (!a.empty() && a.back() == 0) a.pop_back();
    }
    Residues from(const Whole& f) const {
      Residues r;
      for (const BigInt& c : f) {
        int64_t n = 0;
        (c % BigInt(int64_t(p))).small(n);
        r.push_back(uint64_t(n < 0 ? n + int64_t(p) : n));
      }
      trim(r);
      return r;
    }
    Residues scaled(Residues a, uint64_t c) const {
      for (uint64_t& x : a) x = x * c % p;
      return a;
    }
    Residues monic(const Residues& a) const { return a.empty() ? a : scaled(a, inverse(a.back())); }
    Residues minus(Residues a, const Residues& b) const {
      a.resize(std::max(a.size(), b.size()));
      for (size_t k = 0; k < b.size(); ++k) a[k] = (a[k] + p - b[k]) % p;
      trim(a);
      return a;
    }
    Residues times(const Residues& a, const Residues& b) const {
      if (a.empty() || b.empty()) return {};
      Residues r(a.size() + b.size() - 1);
      for (size_t i = 0; i < a.size(); ++i)
        for (size_t j = 0; j < b.size(); ++j) add(r[i + j], a[i], b[j]);
      for (uint64_t& x : r) x %= p;
      trim(r);
      return r;
    }
    Residues divide(Residues& a, const Residues& b) const {  // a becomes the rest
      Residues q(a.size() < b.size() ? 0 : a.size() - b.size() + 1);
      const uint64_t c = inverse(b.back());
      for (size_t from = q.size(); from-- > 0;) {
        const uint64_t n = a[from + b.size() - 1] % p * c % p;
        q[from] = n;
        if (n)
          for (size_t k = 0; k + 1 < b.size(); ++k) add(a[from + k], p - n, b[k]);
      }
      if (!q.empty()) a.resize(b.size() - 1);
      for (uint64_t& x : a) x %= p;
      trim(a);
      return q;
    }
    Residues rest(Residues a, const Residues& b) const {
      divide(a, b);
      return a;
    }
    Residues gcd(Residues a, Residues b) const {
      while (!b.empty()) a = std::exchange(b, rest(std::move(a), b));
      return monic(a);
    }
    // The s with s * a = 1 modulo b.
    Residues inverse(const Residues& a, const Residues& b) const {
      Residues r = b, t = rest(a, b), s, u{1};
      while (t.size() > 1) {
        const Residues q = divide(r, t);
        std::swap(r, t);
        s = std::exchange(u, minus(s, times(q, u)));
      }
      return scaled(u, inverse(t.at(0)));
    }
    Residues derivative(const Residues& a) const {
      Residues r;
      for (size_t k = 1; k < a.size(); ++k) r.push_back(a[k] * (k % p) % p);
      trim(r);
      return r;
    }
    Residues power(Residues a, uint64_t n, const Residues& f, PolynomialWork& w) const {
      Residues r{1};
      for (; n; n >>= 1) {
        w.use(1 + f.size() * f.size() / 64);
        if (n & 1) r = rest(times(r, a), f);
        a = rest(times(a, a), f);
      }
      return r;
    }
    // The monic factors of f, which is monic and has no square. x^(p^d) - x is the product of all monic polynomials
    // that cannot be divided further whose degrees divide d; half of the powers a^((p^d - 1) / 2) are 1.
    std::vector<Residues> factors(Residues f, PolynomialWork& w) const {
      std::vector<Residues> r;
      Residues x{0, 1};
      for (size_t d = 1; f.size() > 2 * d; ++d) {
        x = power(rest(x, f), p, f, w);
        const Residues g = gcd(f, minus(x, {0, 1}));
        if (g.size() > 1) {
          split(g, d, r, w);
          divideOut(f, g);
        }
      }
      if (f.size() > 1) r.push_back(f);
      return r;
    }
    void divideOut(Residues& f, const Residues& g) const { f = divide(f, g); }
    // The factors of f, which all have the degree d.
    void split(const Residues& f, size_t d, std::vector<Residues>& r, PolynomialWork& w) const {
      if (f.size() == d + 1) {
        r.push_back(f);
        return;
      }
      std::mt19937_64 random(f.size() * 7919 + d);
      while (true) {
        Residues a(f.size() - 1);
        for (uint64_t& c : a) c = random() % p;
        trim(a);
        if (a.size() < 2) continue;
        // a^((p^d - 1) / 2) = (a * a^p * ... * a^(p^(d - 1)))^((p - 1) / 2)
        Residues b = a, all = a;
        for (size_t k = 1; k < d; ++k) {
          b = power(b, p, f, w);
          all = rest(times(all, b), f);
        }
        const Residues g = gcd(f, minus(power(all, (p - 1) / 2, f, w), {1}));
        if (g.size() < 2 || g.size() == f.size()) continue;
        split(g, d, r, w);
        Residues h = f;
        divideOut(h, g);
        split(monic(h), d, r, w);
        return;
      }
    }
  };

  // The monic factors of f modulo the first power of the prime that is larger than bound. With the products B of the
  // other factors and S * B + ... = 1, the errors of the factors are (f - product) * S modulo each factor.
  // Ref: Collins & Encarnacion (1996), section 2.1, the method of Wang.
  static std::vector<Whole> lift(const Whole& f, const std::vector<Residues>& local, uint64_t prime,
                                 const BigInt& bound, BigInt& power, PolynomialWork& w) {
    const Modulus m{prime};
    const BigInt base = BigInt(int64_t(prime));
    const uint64_t first = m.inverse(m.from(f).back());
    std::vector<Residues> basis;
    std::vector<Whole> r;
    for (size_t k = 0; k < local.size(); ++k) {
      Residues others{1};
      for (size_t j = 0; j < local.size(); ++j)
        if (j != k) others = m.rest(m.times(others, local[j]), local[k]);
      basis.push_back(m.scaled(m.inverse(others, local[k]), first));
      Whole g;
      for (const uint64_t c : local[k]) g.push_back(BigInt(int64_t(c)));
      r.push_back(g);
    }
    for (power = base; !(power > bound); power = power * base) {
      Whole all{f.back()};
      const BigInt next = power * base;
      for (const Whole& g : r) {
        w.use(all.size() * g.size());
        all = times(all, g);
        for (BigInt& c : all) c = c % next;
      }
      Whole error(f.size());
      for (size_t k = 0; k < f.size(); ++k) error[k] = (f[k] - all[k]) % next / power;
      const Residues e = m.from(error);
      for (size_t k = 0; k < r.size(); ++k) {
        const Residues d = m.rest(m.times(m.rest(e, local[k]), basis[k]), local[k]);
        for (size_t j = 0; j < d.size(); ++j) r[k][j] = r[k][j] + power * BigInt(int64_t(d[j]));
      }
    }
    return r;
  }
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_PolynomialFactors_H
